-- Stock mGBA Lua 720x480 HD UI PoC (Way B empirical probe & v4 Team Preview renderer)
-- Tests:
--   1. Unused I/O register write interception (0x04FFF800 / 0x04FFF804) via setWatchpoint
--   2. Reading EWRAM HPT1 packet + UTF-8 Japanese/Kanji title + 12 Pokemon + TypeDisplayPolicy
--   3. Rendering 720x480 (3:2 fixed) v4 Horizontal 6-vs-6 Team Preview with FreeType & real 1x PNG sprites
--   4. Observing stock mgba-qt canvas:newLayer(720, 480) coordinate & layout behavior

local IO_CTRL = 0x04FFF800
local IO_SEQ  = 0x04FFF802
local IO_PTR  = 0x04FFF804
local PKT_MAGIC = 0x31545048 -- "HPT1"

local SPRITE_DIR = os.getenv("POKE_HD_SPRITES") or "/tmp/poketopia_hd_sprites"
local OUT_DIR    = os.getenv("POKE_HD_OUT") or "/tmp"
local FONT_PATH  = os.getenv("POKE_HD_FONT") or "/usr/share/fonts/opentype/ipaexfont-gothic/ipaexg.ttf"
local AUTO_EXIT  = os.getenv("POKE_HD_AUTO_EXIT") == "1"

local logLines = {}
local function logMsg(s)
    table.insert(logLines, s)
    if console and console.log then
        console:log(s)
    end
end

local function flushLog()
    local f = io.open(OUT_DIR .. "/mgba_hd_lua_probe.log", "w")
    if f then
        f:write(table.concat(logLines, "\n") .. "\n")
        f:close()
    end
end

local SPECIES_NAMES = {
    [1400] = "コライドン",
    [1379] = "ハバタクカミ",
    [727]  = "ガオガエン",
    [812]  = "ゴリランダー",
    [1230] = "ウーラオス(連撃)",
    [892]  = "ウーラオス(一撃)",
    [591]  = "モロバレル",
    [1089] = "アルセウス",
    [1401] = "ミライドン",
    [1192] = "シルヴァディ",
    [1395] = "パオジアン",
}

local ABILITY_NAMES = {
    [288] = "ひひいろのこどう",
    [281] = "こだいかっせい",
    [22]  = "いかく",
    [229] = "グラスメイカー",
    [260] = "ふかしのこぶし",
    [144] = "さいせいりょく",
    [121] = "マルチタイプ",
    [289] = "ハドロンエンジン",
    [225] = "ARシステム",
    [285] = "わざわいのつるぎ",
}

local ITEM_NAMES = {
    [759] = "クリアチャーム",
    [481] = "きあいのタスキ",
    [523] = "オボンのみ",
    [503] = "とつげきチョッキ",
    [444] = "こだわりスカーフ",
    [496] = "ゴツゴツメット",
    [266] = "せいれいプレート",
    [442] = "こだわりハチマキ",
    [443] = "こだわりメガネ",
    [287] = "フェアリーメモリ",
}

local MOVE_NAMES = {
    [804] = "アクセルブレイク",
    [394] = "フレアドライブ",
    [370] = "インファイト",
    [182] = "まもる",
    [585] = "ムーンフォース",
    [247] = "シャドーボール",
    [252] = "ねこだまし",
    [575] = "すてゼリフ",
    [746] = "すいりゅうれんだ",
    [745] = "あんこくきょうだ",
    [449] = "さばきのつぶて",
    [245] = "しんそく",
}

local TYPE_NAMES = {
    [1] = "ノーマル", [2] = "かくとう", [3] = "ひこう", [4] = "どく",
    [5] = "じめん", [6] = "いわ", [7] = "むし", [8] = "ゴースト",
    [9] = "はがね", [10] = "？？？", [11] = "ほのお", [12] = "みず",
    [13] = "くさ", [14] = "でんき", [15] = "エスパー", [16] = "こおり",
    [17] = "ドラゴン", [18] = "あく", [19] = "フェアリー",
}

local imageCache = {}
local function loadCachedImage(fname)
    if imageCache[fname] == nil then
        local ok, img = pcall(image.load, SPRITE_DIR .. "/" .. fname)
        imageCache[fname] = (ok and img) or false
    end
    return imageCache[fname] or nil
end

local function readCString(addr, maxLen)
    local bytes = {}
    for i = 0, maxLen - 1 do
        local b = emu:read8(addr + i)
        if b == 0 then break end
        bytes[#bytes + 1] = string.char(b)
    end
    return table.concat(bytes)
end

local function readMon(base)
    local m = {}
    m.species = emu:read16(base + 0)
    m.item    = emu:read16(base + 2)
    m.ability = emu:read16(base + 4)
    m.moves   = {
        emu:read16(base + 6),
        emu:read16(base + 8),
        emu:read16(base + 10),
        emu:read16(base + 12),
    }
    m.level             = emu:read8(base + 14)
    m.teraType          = emu:read8(base + 15)
    m.type1             = emu:read8(base + 16)
    m.type2             = emu:read8(base + 17)
    m.typeDisplayPolicy = emu:read8(base + 18)
    m.selectionOrder    = emu:read8(base + 19)
    m.stats = {
        emu:read16(base + 20),
        emu:read16(base + 22),
        emu:read16(base + 24),
        emu:read16(base + 26),
        emu:read16(base + 28),
        emu:read16(base + 30),
    }
    return m
end

local function readPacket(addr)
    if addr < 0x02000000 or addr >= 0x02040000 then
        return nil
    end
    local magic = emu:read32(addr)
    if magic ~= PKT_MAGIC then
        return nil
    end
    local pkt = {
        magic     = magic,
        version   = emu:read16(addr + 4),
        screenId  = emu:read16(addr + 6),
        sequence  = emu:read32(addr + 8),
        focusSide = emu:read8(addr + 12),
        focusSlot = emu:read8(addr + 13),
        detailTab = emu:read8(addr + 14),
        pickCount = emu:read8(addr + 15),
        titleUtf8 = readCString(addr + 16, 64),
        player    = {},
        opponent  = {},
    }
    for i = 0, 5 do
        pkt.player[i + 1]   = readMon(addr + 80 + i * 32)
        pkt.opponent[i + 1] = readMon(addr + 272 + i * 32)
    end
    return pkt
end

local function fillRect(p, x, y, w, h, color)
    p:setFill(true)
    p:setStrokeWidth(0)
    p:setFillColor(color)
    p:drawRectangle(x, y, w, h)
end

local function strokeRect(p, x, y, w, h, color, sw)
    p:setFill(false)
    p:setStrokeWidth(sw or 1)
    p:setStrokeColor(color)
    p:drawRectangle(x, y, w, h)
end

local function drawText(p, text, x, y, size, color)
    p:setFontSize(size)
    p:setFill(true)
    p:setStrokeWidth(0)
    p:setFillColor(color)
    p:drawText(text, x, y)
end

-- Render 720x480 v4 Horizontal 6-vs-6 Team Preview onto target mImage
local function renderTeamPreviewV4(img, pkt, overrideTab)
    local p = image.newPainter(img)
    p:setBlend(true)
    p:loadFont(FONT_PATH)

    local tab = overrideTab or pkt.detailTab

    -- Background: colosseum dark navy hierarchy (no heavy borders everywhere)
    fillRect(p, 0, 0, 720, 480, 0xFF0E131D)
    -- Top header bar (0..38)
    fillRect(p, 0, 0, 720, 38, 0xFF172030)
    fillRect(p, 0, 37, 720, 1, 0xFF2D3C55)
    drawText(p, pkt.titleUtf8, 16, 10, 13, 0xFFF2F5FA)
    drawText(p, "Lv.50 固定  720x480 (3:2)", 505, 13, 10, 0xFF9FB2CC)

    -- Column headers (y=44..64)
    fillRect(p, 12, 44, 342, 22, 0xFF162840)  -- Player cool tint
    drawText(p, "あなたの手持ち（6体 → 4体選出）", 22, 48, 12, 0xFF7EC8FF)
    fillRect(p, 366, 44, 342, 22, 0xFF331B24) -- Opponent warm tint
    drawText(p, "相手の手持ち（6体）", 376, 48, 12, 0xFFFF9898)

    local holdIcon = loadCachedImage("hold_icon.png")

    local function drawPartyColumn(list, startX, isOpponent)
        for i = 1, 6 do
            local m = list[i]
            local ry = 70 + (i - 1) * 40
            local focused = ((not isOpponent and pkt.focusSide == 0) or (isOpponent and pkt.focusSide == 1))
                and (pkt.focusSlot == (i - 1))
            local picked = (not isOpponent) and (m.selectionOrder > 0)

            -- Row luminance hierarchy (focused brightest, picked highlighted, unselected dimmed)
            local rowBg = 0xFF141B27
            if focused then
                rowBg = 0xFF223047
            elseif picked then
                rowBg = 0xFF1B273A
            end
            fillRect(p, startX, ry, 342, 36, rowBg)

            if focused then
                -- Single focus indicator: gold left bar + subtle outer outline
                fillRect(p, startX, ry, 4, 36, 0xFFF5C542)
                strokeRect(p, startX, ry, 342, 36, 0xFF8C7328, 1)
            end

            -- Selection number badge (player side, large & prominent per Sakurai UI)
            local iconX = startX + 8
            if not isOpponent then
                if picked then
                    fillRect(p, startX + 8, ry + 6, 22, 24, 0xFFF5C542)
                    drawText(p, tostring(m.selectionOrder), startX + 14, ry + 9, 15, 0xFF121620)
                else
                    fillRect(p, startX + 8, ry + 6, 22, 24, 0xFF1D2636)
                    drawText(p, "-", startX + 16, ry + 10, 13, 0xFF5A6B82)
                end
                iconX = startX + 34
            end

            -- Real 32x32 1x nearest-neighbor Pokemon icon
            local ico = loadCachedImage("icon_" .. tostring(m.species) .. ".png")
            if ico then
                img:drawImage(ico, iconX, ry + 2)
            end

            -- Species name (bright if focused/picked, muted if unselected)
            local nameColor = (focused or picked or isOpponent) and 0xFFF0F4FA or 0xFF9AA8BC
            local spName = SPECIES_NAMES[m.species] or ("#" .. tostring(m.species))
            drawText(p, spName, iconX + 36, ry + 5, 11, nameColor)
            drawText(p, "Lv." .. tostring(m.level), iconX + 36, ry + 21, 9, 0xFF8394AB)

            -- Type display honoring 3-value TypeDisplayPolicy
            local typeX = startX + 212
            if m.typeDisplayPolicy == 2 then
                -- TYPE_DISPLAY_HIDDEN (e.g. Arceus Plate protection)
                fillRect(p, typeX, ry + 9, 102, 18, 0xFF2D2538)
                drawText(p, "? タイプ非公開", typeX + 6, ry + 12, 9.5, 0xFFE3C8FF)
            elseif m.typeDisplayPolicy == 1 then
                -- TYPE_DISPLAY_BASE_ONLY (e.g. Silvally base Normal only)
                local tBase = loadCachedImage("type_1.png")
                if tBase then img:drawImage(tBase, typeX, ry + 10) end
                drawText(p, "基本のみ", typeX + 36, ry + 12, 9, 0xFFAAB8CC)
            else
                -- TYPE_DISPLAY_PUBLIC (e.g. Urshifu & standard species)
                local t1 = loadCachedImage("type_" .. tostring(m.type1) .. ".png")
                if t1 then img:drawImage(t1, typeX, ry + 10) end
                if m.type2 ~= m.type1 then
                    local t2 = loadCachedImage("type_" .. tostring(m.type2) .. ".png")
                    if t2 then img:drawImage(t2, typeX + 36, ry + 10) end
                end
            end

            -- 1x (8x8) held item indicator placed at row right edge (never overlapping icon)
            if m.item > 0 and holdIcon then
                img:drawImage(holdIcon, startX + 324, ry + 14)
            end
        end
    end

    drawPartyColumn(pkt.player, 12, false)
    drawPartyColumn(pkt.opponent, 366, true)

    -- Bottom detail band (y=316..444): selected Pokemon 64x64 sprite + metadata + [L/R] Moves/Stats tab
    fillRect(p, 12, 316, 696, 128, 0xFF151E2D)
    fillRect(p, 12, 316, 696, 2, 0xFF2B3A52)

    local sel = (pkt.focusSide == 0) and pkt.player[pkt.focusSlot + 1] or pkt.opponent[pkt.focusSlot + 1]
    local front = loadCachedImage("front_" .. tostring(sel.species) .. ".png")
    if front then
        img:drawImage(front, 24, 344)
    end

    local selName = SPECIES_NAMES[sel.species] or ("#" .. tostring(sel.species))
    drawText(p, selName, 100, 326, 16, 0xFFFFFFFF)
    drawText(p, "Lv." .. tostring(sel.level), 220, 330, 12, 0xFFA8B9D0)

    local t1 = loadCachedImage("type_" .. tostring(sel.type1) .. ".png")
    if t1 then img:drawImage(t1, 100, 350) end
    if sel.type2 ~= sel.type1 then
        local t2 = loadCachedImage("type_" .. tostring(sel.type2) .. ".png")
        if t2 then img:drawImage(t2, 136, 350) end
    end

    drawText(p, "特性: " .. (ABILITY_NAMES[sel.ability] or "-"), 100, 376, 12, 0xFFD9E3F0)
    drawText(p, "持物: " .. (ITEM_NAMES[sel.item] or "なし"), 100, 396, 12, 0xFFD9E3F0)
    drawText(p, "テラス: " .. (TYPE_NAMES[sel.teraType] or "-"), 100, 416, 12, 0xFFFFB673)

    -- Right half of detail band (x=310..700): [L/R] Moves / Stats tab
    local tabMovesBg = (tab == 0) and 0xFF283A56 or 0xFF1B2435
    local tabStatsBg = (tab == 1) and 0xFF283A56 or 0xFF1B2435
    fillRect(p, 316, 324, 90, 22, tabMovesBg)
    fillRect(p, 412, 324, 90, 22, tabStatsBg)
    drawText(p, "[L] 技", 342, 328, 12, (tab == 0) and 0xFFF5C542 or 0xFF8E9EB5)
    drawText(p, "[R] 能力", 432, 328, 12, (tab == 1) and 0xFFF5C542 or 0xFF8E9EB5)

    if tab == 0 then
        -- 2x2 moves grid including 14-char move stress test in slot 4
        local displayMoves = {
            MOVE_NAMES[sel.moves[1]] or "アクセルブレイク",
            MOVE_NAMES[sel.moves[2]] or "フレアドライブ",
            MOVE_NAMES[sel.moves[3]] or "インファイト",
            "アルティメットドラゴンバーン",
        }
        for idx = 1, 4 do
            local col = (idx - 1) % 2
            local row = math.floor((idx - 1) / 2)
            local mx = 314 + col * 196
            local my = 354 + row * 40
            fillRect(p, mx, my, 190, 34, 0xFF1D283B)
            drawText(p, displayMoves[idx], mx + 6, my + 11, 8.8, 0xFFF2F6FC)
        end
    else
        local statLabels = { "HP", "攻撃", "防御", "特攻", "特防", "素早" }
        for idx = 1, 6 do
            local sy = 352 + (idx - 1) * 14
            local val = sel.stats[idx] or 100
            drawText(p, statLabels[idx], 318, sy, 11, 0xFFB8C7DC)
            drawText(p, string.format("%3d", val), 356, sy, 11, 0xFFFFFFFF)
            fillRect(p, 392, sy + 2, 280, 9, 0xFF1E2A3D)
            local barW = math.min(280, math.floor(val * 280 / 230))
            local barColor = (idx == 6) and 0xFF5CD68D or 0xFF5BA4F5
            fillRect(p, 392, sy + 2, barW, 9, barColor)
        end
    end

    -- Footer: controls guide ONLY (y=450..480)
    fillRect(p, 0, 450, 720, 30, 0xFF0A0E16)
    fillRect(p, 0, 450, 720, 1, 0xFF233045)
    drawText(p, "[A]選出  [L/R]技 / 能力  [X]詳細拡大  [Y]並替  [B]戻", 16, 458, 12, 0xFFBCCAE0)
end

-- State tracked across callbacks
local capturedPtr = 0
local ioCtrlHits = 0
local ioPtrHits = 0
local rendered = false
local overlayLayer = nil
local frameCount = 0

local function trySetWatchpoints()
    if not emu.setWatchpoint then
        logMsg("WATCHPOINT_API: unavailable on emu")
        return
    end
    local wpWrite = C and C.WATCHPOINT_TYPE and C.WATCHPOINT_TYPE.WRITE or 1
    local ok1, id1 = pcall(function()
        return emu:setWatchpoint(function()
            ioPtrHits = ioPtrHits + 1
            -- ARM stores ptr to 0x04FFF804; read current value from CPU registers or known EWRAM scan
            local r0 = emu.readRegister and emu:readRegister("r0") or 0
            local r1 = emu.readRegister and emu:readRegister("r1") or 0
            local r2 = emu.readRegister and emu:readRegister("r2") or 0
            local r3 = emu.readRegister and emu:readRegister("r3") or 0
            for _, reg in ipairs({ r0, r1, r2, r3 }) do
                if reg >= 0x02000000 and reg < 0x02040000 and emu:read32(reg) == PKT_MAGIC then
                    capturedPtr = reg
                    break
                end
            end
            logMsg(string.format("WP_IO_PTR hit #%d pc=0x%08X capturedPtr=0x%08X",
                ioPtrHits, emu:readRegister("pc"), capturedPtr))
            flushLog()
        end, IO_PTR, wpWrite)
    end)
    local ok2, id2 = pcall(function()
        return emu:setWatchpoint(function()
            ioCtrlHits = ioCtrlHits + 1
            logMsg(string.format("WP_IO_CTRL hit #%d pc=0x%08X capturedPtr=0x%08X",
                ioCtrlHits, emu:readRegister("pc"), capturedPtr))
            flushLog()
        end, IO_CTRL, wpWrite)
    end)
    logMsg(string.format("WATCHPOINT_SETUP ptr=(%s,%s) ctrl=(%s,%s)",
        tostring(ok1), tostring(id1), tostring(ok2), tostring(id2)))
end

local function findPacketInEwram()
    if capturedPtr ~= 0 and emu:read32(capturedPtr) == PKT_MAGIC then
        return capturedPtr
    end
    -- Fallback scan of EWRAM 4-byte aligned addresses if watchpoint didn't capture reg
    for addr = 0x02000000, 0x0203FE00, 4 do
        if emu:read32(addr) == PKT_MAGIC then
            return addr
        end
    end
    return 0
end

local function onFrameInner()
    frameCount = frameCount + 1
    if frameCount == 1 or frameCount == 60 or frameCount == 180 or frameCount == 360 then
        logMsg(string.format("FRAME %d ioCtrlHits=%d ioPtrHits=%d", frameCount, ioCtrlHits, ioPtrHits))
        flushLog()
    end
    -- Drive Title -> Main Menu automatically during PoC probe (tap START + A across intro/title)
    if AUTO_EXIT then
        if frameCount == 120 or frameCount == 180 or frameCount == 240 or frameCount == 300 or frameCount == 360 or frameCount == 420 then
            emu:addKey(C.GBA_KEY.START)
        elseif frameCount == 126 or frameCount == 186 or frameCount == 246 or frameCount == 306 or frameCount == 366 or frameCount == 426 then
            emu:clearKey(C.GBA_KEY.START)
        end
    end

    if not rendered and (ioCtrlHits > 0 or (AUTO_EXIT and frameCount == 500)) then
        local ptr = findPacketInEwram()
        local pkt = (ptr ~= 0) and readPacket(ptr) or nil
        if pkt then
            logMsg(string.format("PACKET_OK addr=0x%08X seq=%d screenId=%d title=%s opp0Policy=%d opp1Policy=%d",
                ptr, pkt.sequence, pkt.screenId, pkt.titleUtf8,
                pkt.opponent[1].typeDisplayPolicy, pkt.opponent[2].typeDisplayPolicy))

            -- Inspect canvas metrics BEFORE creating 720x480 layer
            local movesImg = image.new(720, 480)
            renderTeamPreviewV4(movesImg, pkt, 0)
            movesImg:save(OUT_DIR .. "/hd_poc_720x480_moves.png")

            local statsImg = image.new(720, 480)
            renderTeamPreviewV4(statsImg, pkt, 1)
            statsImg:save(OUT_DIR .. "/hd_poc_720x480_stats.png")

            if canvas then
                logMsg(string.format("CANVAS_BEFORE w=%d h=%d screenW=%d screenH=%d",
                    canvas:width(), canvas:height(), canvas:screenWidth(), canvas:screenHeight()))
                if not overlayLayer then
                    overlayLayer = canvas:newLayer(720, 480)
                end
                if overlayLayer then
                    overlayLayer:setPosition(0, 0)
                    overlayLayer.image:drawImageOpaque(movesImg, 0, 0)
                    overlayLayer:update()
                    canvas:update()
                    logMsg(string.format("CANVAS_AFTER  w=%d h=%d screenW=%d screenH=%d",
                        canvas:width(), canvas:height(), canvas:screenWidth(), canvas:screenHeight()))
                    logMsg("SAVED_720x480_PNGS OK")
                else
                    logMsg("CANVAS_NEWLAYER_FAILED")
                end
            else
                logMsg("CANVAS_NIL_SAVED_STANDALONE_PNGS OK")
            end

            -- Save native core screenshot to compare what emu:screenshot() captures
            emu:screenshot(OUT_DIR .. "/hd_poc_core_screenshot.png")
            rendered = true
            flushLog()
        elseif AUTO_EXIT and frameCount >= 520 then
            logMsg("TIMEOUT_NO_PACKET ioCtrlHits=" .. tostring(ioCtrlHits) .. " ioPtrHits=" .. tostring(ioPtrHits))
            flushLog()
            rendered = true
        end
    end
end

local function onFrame()
    local ok, err = pcall(onFrameInner)
    if not ok then
        logMsg("LUA_ERROR: " .. tostring(err))
        flushLog()
    end
end

logMsg("HD_OVERLAY_POC_LOADED")
trySetWatchpoints()
callbacks:add("frame", onFrame)
flushLog()
