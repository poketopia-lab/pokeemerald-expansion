#!/usr/bin/env python3
"""Import DP/PL and HGSS BGM tracks and DS instrument samples from pokeemerald-rogue.

Reads the local Pokabbie/pokeemerald-rogue (expansion branch) checkout, converts
the 324 missing DS .aif direct-sound samples to .wav files with exact GBA pitch
(agbp), loop (smpl), and loop-end (agbl) chunks for wav2agb -b parity with
aif2pcm, copies the 142 DP/PL/HGSS .mid tracks, rewrites the 83 transitive DS
voicegroups and keysplit tables into collision-free custom_ds namespaces, and
generates isolated include files plus tools/custom_bgm/sources.tsv.
"""

from __future__ import annotations

import argparse
import hashlib
import math
import re
import shutil
import struct
import subprocess
from pathlib import Path

REPO_URL = "https://github.com/Pokabbie/pokeemerald-rogue"
EXPECTED_BRANCH = "expansion"
DS_MIDI_RE = re.compile(r"^mus_(dp|hg|pl)_.+\.mid$")
ROOT_VG_MAP = {
    191: "custom_ds_dp",
    229: "custom_ds_hgss",
}
FIRST_CUSTOM_SONG_ID = 610  # Immediately after PH_NURSE_SOLO (609)


def file_sha256(path: Path) -> str:
    """Return lowercase hex SHA-256 digest of a file."""
    return hashlib.sha256(path.read_bytes()).hexdigest()


def decode_ieee80(raw: bytes) -> float:
    """Decode an 80-bit big-endian IEEE 754 extended float (AIFF sample rate)."""
    if len(raw) != 10:
        raise ValueError(f"Expected 10 bytes for IEEE80, got {len(raw)}")
    expon = ((raw[0] & 0x7F) << 8) | raw[1]
    hi_mant, lo_mant = struct.unpack(">II", raw[2:10])
    sign = -1.0 if (raw[0] & 0x80) else 1.0
    if expon == 0 and hi_mant == 0 and lo_mant == 0:
        return 0.0
    if expon == 0x7FFF:
        return math.inf * sign
    expon -= 16383
    val = math.ldexp(float(hi_mant), expon - 31) + math.ldexp(float(lo_mant), expon - 63)
    return sign * val


def parse_aiff(path: Path) -> dict[str, object]:
    """Parse an AIFF file's COMM, MARK, INST, and SSND chunks matching aif2pcm."""
    data = path.read_bytes()
    if len(data) < 12 or data[:4] != b"FORM" or data[8:12] != b"AIFF":
        raise ValueError(f"Not a valid AIFF file: {path}")

    pos = 12
    channels = 1
    sample_size = 8
    sample_rate = 0.0
    num_sample_frames = 0
    markers: dict[int, int] = {}
    midi_note = 60
    loop_start_id = 0
    loop_end_id = 0
    has_inst_loop = False
    pcm_raw = b""

    while pos + 8 <= len(data):
        chunk_id = data[pos : pos + 4]
        chunk_size = struct.unpack(">I", data[pos + 4 : pos + 8])[0]
        pos += 8
        chunk = data[pos : pos + chunk_size]
        pos += chunk_size + (chunk_size & 1)

        if chunk_id == b"COMM":
            channels = struct.unpack(">H", chunk[0:2])[0]
            num_sample_frames = struct.unpack(">I", chunk[2:6])[0]
            sample_size = struct.unpack(">H", chunk[6:8])[0]
            sample_rate = decode_ieee80(chunk[8:18])
            if channels != 1:
                raise ValueError(f"Expected mono AIFF, got {channels} channels: {path}")
            if sample_size not in (8, 16):
                raise ValueError(f"Unsupported AIFF sample_size={sample_size}: {path}")
        elif chunk_id == b"MARK":
            num_markers = struct.unpack(">H", chunk[0:2])[0]
            mpos = 2
            for _ in range(num_markers):
                mid = struct.unpack(">H", chunk[mpos : mpos + 2])[0]
                mframe = struct.unpack(">I", chunk[mpos + 2 : mpos + 6])[0]
                name_len = chunk[mpos + 6]
                mpos += 7 + name_len + (1 if (name_len % 2 == 0) else 0)
                markers[mid] = mframe
        elif chunk_id == b"INST":
            midi_note = chunk[0]
            loop_type = struct.unpack(">H", chunk[8:10])[0]
            if loop_type != 0:
                has_inst_loop = True
                loop_start_id = struct.unpack(">H", chunk[10:12])[0]
                loop_end_id = struct.unpack(">H", chunk[12:14])[0]
        elif chunk_id == b"SSND":
            offset = struct.unpack(">I", chunk[0:4])[0]
            pcm_raw = chunk[8 + offset :]

    # Match aif2pcm sample conversion: 16-bit big-endian -> high byte signed 8-bit
    if sample_size == 16:
        sample_count = len(pcm_raw) // 2
        signed8 = bytes(pcm_raw[i * 2] for i in range(sample_count))
    else:
        signed8 = pcm_raw

    has_loop = False
    loop_start = 0
    num_samples = num_sample_frames if num_sample_frames > 0 else len(signed8)
    if has_inst_loop and markers:
        if loop_start_id in markers:
            loop_start = markers[loop_start_id]
            has_loop = True
        if loop_end_id in markers:
            end_pos = markers[loop_end_id]
            if end_pos < loop_start:
                loop_start = end_pos
                has_loop = True
            num_samples = end_pos

    if num_samples > len(signed8):
        num_samples = len(signed8)

    return {
        "sample_rate": sample_rate,
        "midi_note": midi_note,
        "has_loop": has_loop,
        "loop_start": loop_start,
        "num_samples": num_samples,
        "signed8": signed8,
    }


def write_wav_for_wav2agb(dest: Path, info: dict[str, object]) -> None:
    """Write an 8-bit unsigned PCM WAV with smpl, agbp, and agbl chunks.

    Reproduces aif2pcm's exact 16-byte GBA DirectSound header and PCM payload
    when compiled by tools/wav2agb/wav2agb -b.
    """
    sample_rate = float(info["sample_rate"])
    midi_note = int(info["midi_note"])
    has_loop = bool(info["has_loop"])
    loop_start = int(info["loop_start"])
    num_samples = int(info["num_samples"])
    signed8: bytes = info["signed8"]  # type: ignore[assignment]

    # Convert signed 8-bit PCM (-128..127) to WAV unsigned 8-bit PCM (0..255).
    unsigned8 = bytes((b ^ 0x80) for b in signed8)
    sr_int = max(1, int(round(sample_rate)))

    def riff_chunk(tag: bytes, payload: bytes) -> bytes:
        pad = b"\x00" if (len(payload) & 1) else b""
        return tag + struct.pack("<I", len(payload)) + payload + pad

    fmt_payload = struct.pack("<HHIIHH", 1, 1, sr_int, sr_int, 1, 8)
    data_payload = unsigned8

    # smpl chunk: 36 bytes header + optional 24-byte loop struct
    if has_loop:
        loop_end_inclusive = max(0, num_samples - 1)
        smpl_payload = struct.pack(
            "<IIIIIIIIIIIIIII",
            0,  # manufacturer
            0,  # product
            int(round(1e9 / sr_int)),  # samplePeriod
            midi_note,  # midiUnityNote
            0,  # midiPitchFraction
            0,  # smpteFormat
            0,  # smpteOffset
            1,  # numSampleLoops
            0,  # samplerData
            0,  # cuePointId
            0,  # loopType (forward)
            loop_start,  # loopStart
            loop_end_inclusive,  # loopEnd (inclusive; wav2agb adds +1)
            0,  # fraction
            0,  # playCount
        )
    else:
        smpl_payload = struct.pack(
            "<IIIIIIIII",
            0,
            0,
            int(round(1e9 / sr_int)),
            midi_note,
            0,
            0,
            0,
            0,
            0,
        )

    # Exact GBA pitch value matching aif2pcm: (uint32_t)(sample_rate * 1024)
    agb_pitch = int(sample_rate * 1024.0) & 0xFFFFFFFF
    agbp_payload = struct.pack("<I", agb_pitch)
    agbl_payload = struct.pack("<I", max(0, num_samples - 1))

    body = (
        b"WAVE"
        + riff_chunk(b"fmt ", fmt_payload)
        + riff_chunk(b"data", data_payload)
        + riff_chunk(b"smpl", smpl_payload)
        + riff_chunk(b"agbp", agbp_payload)
        + riff_chunk(b"agbl", agbl_payload)
    )
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(b"RIFF" + struct.pack("<I", len(body)) + body)


def main() -> int:
    """Import 142 DS BGM MIDIs, 83 voicegroups, keysplit tables, and 324 WAV samples."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--rogue-repo",
        type=Path,
        default=Path("/home/jastin/dev/pokeemerald-rogue/10_repo"),
    )
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
    )
    args = parser.parse_args()

    rogue = args.rogue_repo.resolve()
    root = args.repo_root.resolve()
    if not (rogue / ".git").exists():
        raise RuntimeError(f"Expected git repository at {rogue}")

    commit_sha = subprocess.check_output(["git", "-C", str(rogue), "rev-parse", "HEAD"], text=True).strip()
    branch = subprocess.check_output(["git", "-C", str(rogue), "rev-parse", "--abbrev-ref", "HEAD"], text=True).strip()
    if branch != EXPECTED_BRANCH:
        raise RuntimeError(f"Expected branch '{EXPECTED_BRANCH}', got '{branch}'")

    # Guard: verify existing song_table.inc has exactly FIRST_CUSTOM_SONG_ID entries before our hook.
    song_table_text = (root / "sound/song_table.inc").read_text(encoding="utf-8")
    existing_songs = re.findall(r"^\s*song\s+\w+", song_table_text, re.M)
    if len(existing_songs) != FIRST_CUSTOM_SONG_ID:
        raise RuntimeError(f"Expected {FIRST_CUSTOM_SONG_ID} songs in sound/song_table.inc, found {len(existing_songs)}")

    # Parse rogue songs.mk and song_table.inc
    songs_mk = (rogue / "songs.mk").read_text(encoding="utf-8", errors="replace")
    rogue_song_table = (rogue / "sound/song_table.inc").read_text(encoding="utf-8", errors="replace")

    player_map: dict[str, tuple[str, str]] = {}
    for m in re.finditer(r"^\s*song\s+(mus_(?:dp|hg|pl)_\w+)\s*,\s*([^,\s]+)\s*,\s*([^\s]+)", rogue_song_table, re.M):
        player_map[m.group(1)] = (m.group(2), m.group(3))

    midi_flags: dict[str, tuple[int, str]] = {}
    for m in re.finditer(r"^\$\(MID_SUBDIR\)/(mus_(?:dp|hg|pl)_[^\s:]+)\.s:(.*?)(?=\n\$\(MID_SUBDIR\)/|\Z)", songs_mk, re.M | re.S):
        stem = m.group(1)
        body = m.group(2)
        g_match = re.search(r"-G(\d+)", body)
        if not g_match:
            raise RuntimeError(f"Missing -G<vg> in rogue songs.mk for {stem}")
        vg_num = int(g_match.group(1))
        if vg_num not in ROOT_VG_MAP:
            raise RuntimeError(f"Unexpected root voicegroup {vg_num} for {stem}")
        # Extract flags after "$@"
        cmd_match = re.search(r"\$@\s+(.+)", body)
        if not cmd_match:
            raise RuntimeError(f"Missing mid2agb flags for {stem}")
        raw_flags = cmd_match.group(1).strip()
        new_flags = re.sub(rf"-G{vg_num}\b", f"-G_{ROOT_VG_MAP[vg_num]}", raw_flags)
        midi_flags[stem] = (vg_num, new_flags)

    # 1. Copy 142 DS MIDIs
    rogue_mid_dir = rogue / "sound/songs/midi"
    dest_mid_dir = root / "sound/songs/midi"
    ds_midis = sorted(p for p in rogue_mid_dir.glob("*.mid") if DS_MIDI_RE.match(p.name))
    if len(ds_midis) != 142:
        raise RuntimeError(f"Expected 142 DS MIDIs, found {len(ds_midis)}")

    provenance_rows: list[tuple[str, str, str, str, str, str]] = []
    midi_cfg_additions: list[str] = []
    song_id_lines = [
        "#ifndef GUARD_CUSTOM_DS_BGM_IDS_H",
        "#define GUARD_CUSTOM_DS_BGM_IDS_H",
        "",
        "// Auto-generated by tools/custom_bgm/import_rogue_bgm.py",
        f"// Source: {REPO_URL} ({branch}@{commit_sha})",
        "// Credits: CyanSMP64 (DS Songs), Pokabbie, Game Freak",
        "",
        f"#define MUS_CUSTOM_DS_FIRST         {FIRST_CUSTOM_SONG_ID}",
    ]
    song_table_lines = [
        "@ Auto-generated by tools/custom_bgm/import_rogue_bgm.py",
        f"@ Source: {REPO_URL} ({branch}@{commit_sha})",
        "",
    ]

    for idx, src_mid in enumerate(ds_midis):
        stem = src_mid.stem
        dest_mid = dest_mid_dir / src_mid.name
        shutil.copy2(src_mid, dest_mid)

        _, flags_str = midi_flags[stem]
        midi_cfg_additions.append(f"{src_mid.name}:{' ' * max(1, 31 - len(src_mid.name))}{flags_str}")

        song_id = FIRST_CUSTOM_SONG_ID + idx
        const_name = stem.upper()
        song_id_lines.append(f"#define {const_name:<35} {song_id}")

        p_num, prio = player_map.get(stem, ("0", "0"))
        player_sym = "MUSIC_PLAYER_SE2" if p_num == "2" else "MUSIC_PLAYER_BGM"
        song_table_lines.append(f"\tsong {stem}, {player_sym}, {prio}")

        hv = file_sha256(src_mid)
        provenance_rows.append(("midi", f"sound/songs/midi/{src_mid.name}", f"sound/songs/midi/{src_mid.name}", hv, hv, flags_str))

    last_song_id = FIRST_CUSTOM_SONG_ID + len(ds_midis) - 1
    song_id_lines.extend([
        f"#define MUS_CUSTOM_DS_LAST          {last_song_id}",
        f"#define MUS_CUSTOM_DS_COUNT         {len(ds_midis)}",
        "",
        "#endif // GUARD_CUSTOM_DS_BGM_IDS_H",
    ])

    (root / "include/custom/ds_bgm_ids.h").write_text("\n".join(song_id_lines) + "\n", encoding="utf-8", newline="\n")
    (root / "sound/custom_ds_song_table.inc").write_text("\n".join(song_table_lines) + "\n", encoding="utf-8", newline="\n")

    # Update sound/songs/midi/midi.cfg idempotently (strip prior mus_dp/hg/pl lines first)
    midi_cfg_path = dest_mid_dir / "midi.cfg"
    orig_cfg_lines = [
        ln for ln in midi_cfg_path.read_text(encoding="utf-8").splitlines()
        if not DS_MIDI_RE.match(ln.split(":", 1)[0].strip())
    ]
    midi_cfg_path.write_text("\n".join(orig_cfg_lines + midi_cfg_additions) + "\n", encoding="utf-8", newline="\n")

    # 2. Compute transitive voicegroup closure for vg191 & vg229 and rewrite symbols
    vg_out_dir = root / "sound/voicegroups/custom_ds"
    if vg_out_dir.exists():
        shutil.rmtree(vg_out_dir)
    vg_out_dir.mkdir(parents=True, exist_ok=True)

    seen_vgs: set[int] = set()
    queue = sorted(ROOT_VG_MAP.keys())
    used_wave_syms: set[str] = set()
    used_ks_nums: set[int] = set()

    def vg_symbol(num: int) -> str:
        if num in ROOT_VG_MAP:
            return f"voicegroup_{ROOT_VG_MAP[num]}"
        return f"voicegroup_custom_ds_{num:03d}"

    while queue:
        vg = queue.pop(0)
        if vg in seen_vgs:
            continue
        seen_vgs.add(vg)
        src_vg = rogue / f"sound/voicegroups/voicegroup{vg:03d}.inc"
        txt = src_vg.read_text(encoding="utf-8", errors="replace")
        used_wave_syms.update(re.findall(r"DirectSoundWaveData_\w+", txt))
        for ks in re.findall(r"KeySplitTable(\d+)", txt):
            used_ks_nums.add(int(ks))
        for sub in re.findall(r"voicegroup(\d+)", txt):
            sub_i = int(sub)
            if sub_i not in seen_vgs:
                queue.append(sub_i)

        # Rewrite voicegroupNNN -> voicegroup_custom_ds_* and KeySplitTableN -> KeySplitTable_CustomDsN
        rewritten = re.sub(r"\bvoicegroup(\d+)\b", lambda m: vg_symbol(int(m.group(1))), txt)
        rewritten = re.sub(r"\bKeySplitTable(\d+)\b", lambda m: f"KeySplitTable_CustomDs{m.group(1)}", rewritten)
        dst_vg = vg_out_dir / f"{vg_symbol(vg)}.inc"
        dst_vg.write_text(rewritten, encoding="utf-8", newline="\n")

    vg_inc_lines = [
        "@ Auto-generated by tools/custom_bgm/import_rogue_bgm.py",
        f"@ Source: {REPO_URL} ({branch}@{commit_sha})",
        "",
    ]
    for vg in sorted(seen_vgs):
        vg_inc_lines.append(f'.include "sound/voicegroups/custom_ds/{vg_symbol(vg)}.inc"')
    (root / "sound/custom_ds_voice_groups.inc").write_text("\n".join(vg_inc_lines) + "\n", encoding="utf-8", newline="\n")

    # 3. Extract referenced KeySplitTable6..50 blocks from rogue keysplit_tables.inc
    rogue_ks_text = (rogue / "sound/keysplit_tables.inc").read_text(encoding="utf-8", errors="replace")
    ks_blocks = re.split(r"(?=^\.set KeySplitTable\d+,)", rogue_ks_text, flags=re.M)
    ks_out_lines = [
        "@ Auto-generated by tools/custom_bgm/import_rogue_bgm.py",
        f"@ Source: {REPO_URL} ({branch}@{commit_sha})",
        "",
    ]
    extracted_ks: set[int] = set()
    for blk in ks_blocks:
        m = re.match(r"^\.set KeySplitTable(\d+),", blk)
        if m:
            num = int(m.group(1))
            if num in used_ks_nums:
                extracted_ks.add(num)
                ks_out_lines.append(re.sub(r"\bKeySplitTable(\d+)\b", lambda mm: f"KeySplitTable_CustomDs{mm.group(1)}", blk.rstrip()))
                ks_out_lines.append("")
    if extracted_ks != used_ks_nums:
        missing_ks = sorted(used_ks_nums - extracted_ks)
        raise RuntimeError(f"Missing KeySplitTables: {missing_ks}")
    (root / "sound/custom_ds_keysplit_tables.inc").write_text("\n".join(ks_out_lines), encoding="utf-8", newline="\n")

    # 4. Convert 324 missing DirectSoundWaveData .aif -> .wav under sound/direct_sound_samples/custom_ds/
    rogue_direct = (rogue / "sound/direct_sound_data.inc").read_text(encoding="utf-8", errors="replace")
    sym_to_rel: dict[str, str] = {}
    cur_sym: str | None = None
    for line in rogue_direct.splitlines():
        m_sym = re.match(r"^(DirectSoundWaveData_\w+)::", line.strip())
        if m_sym:
            cur_sym = m_sym.group(1)
        m_bin = re.search(r'\.incbin\s+"sound/direct_sound_samples/([^"]+)\.bin"', line)
        if m_bin and cur_sym:
            sym_to_rel[cur_sym] = m_bin.group(1)
            cur_sym = None

    poke_direct = (root / "sound/direct_sound_data.inc").read_text(encoding="utf-8", errors="replace")
    poke_syms = set(re.findall(r"^(DirectSoundWaveData_\w+)::", poke_direct, re.M))
    new_syms = sorted(used_wave_syms - poke_syms)

    wav_out_dir = root / "sound/direct_sound_samples/custom_ds"
    if wav_out_dir.exists():
        shutil.rmtree(wav_out_dir)
    wav_out_dir.mkdir(parents=True, exist_ok=True)

    direct_inc_lines = [
        "@ Auto-generated by tools/custom_bgm/import_rogue_bgm.py",
        f"@ Source: {REPO_URL} ({branch}@{commit_sha})",
        "",
    ]
    total_wav_bytes = 0
    for sym in new_syms:
        rel = sym_to_rel.get(sym)
        if not rel:
            raise RuntimeError(f"Unmapped DirectSoundWaveData symbol: {sym}")
        src_aif = rogue / f"sound/direct_sound_samples/{rel}.aif"
        if not src_aif.exists():
            raise RuntimeError(f"Missing source AIFF: {src_aif}")
        aif_info = parse_aiff(src_aif)
        dst_wav = wav_out_dir / f"{rel}.wav"
        write_wav_for_wav2agb(dst_wav, aif_info)
        total_wav_bytes += dst_wav.stat().st_size

        direct_inc_lines.extend([
            "\t.align 2",
            f"{sym}::",
            f'\t.incbin "sound/direct_sound_samples/custom_ds/{rel}.bin"',
            "",
        ])
        provenance_rows.append((
            "sample",
            f"sound/direct_sound_samples/{rel}.aif",
            f"sound/direct_sound_samples/custom_ds/{rel}.wav",
            file_sha256(src_aif),
            file_sha256(dst_wav),
            f"{sym} sr={aif_info['sample_rate']:.2f} loop={aif_info['has_loop']}",
        ))

    (root / "sound/custom_ds_direct_sound_data.inc").write_text("\n".join(direct_inc_lines), encoding="utf-8", newline="\n")

    # 5. Write tools/custom_bgm/sources.tsv
    tsv_path = root / "tools/custom_bgm/sources.tsv"
    tsv_lines = ["kind\trepo_url\tbranch\tcommit_sha\tupstream_rel_path\tdest_rel_path\tsrc_sha256\tdest_sha256\tnote"]
    for kind, up_rel, dst_rel, s_h, d_h, note in provenance_rows:
        tsv_lines.append(f"{kind}\t{REPO_URL}\t{branch}\t{commit_sha}\t{up_rel}\t{dst_rel}\t{s_h}\t{d_h}\t{note}")
    tsv_path.write_text("\n".join(tsv_lines) + "\n", encoding="utf-8", newline="\n")

    print(f"IMPORTED_MIDIS={len(ds_midis)} (IDs {FIRST_CUSTOM_SONG_ID}..{last_song_id})")
    print(f"IMPORTED_VOICEGROUPS={len(seen_vgs)}, KEYSPLITS={len(extracted_ks)}")
    print(f"IMPORTED_SAMPLES={len(new_syms)} ({total_wav_bytes:,} B = {total_wav_bytes/1024/1024:.2f} MiB)")
    print(f"SOURCES_TSV_ROWS={len(provenance_rows)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
