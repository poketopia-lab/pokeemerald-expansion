	.align 2
voicegroup_custom_ds_hgss:: @ HGSS main
	voice_keysplit voicegroup_custom_ds_233, KeySplitTable_CustomDs35	@ piano
	voice_keysplit voicegroup_custom_ds_234, KeySplitTable_CustomDs36	@ piano 2
	voice_keysplit voicegroup_custom_ds_235, KeySplitTable_CustomDs37	@ piano octave
	voice_keysplit voicegroup_custom_ds_236, KeySplitTable_CustomDs9	@ rhodes 1
	voice_keysplit voicegroup_custom_ds_237, KeySplitTable_CustomDs9	@ rhodes 2
	voice_keysplit voicegroup_custom_ds_238, KeySplitTable_CustomDs36	@ vibraphone
	voice_keysplit voicegroup_custom_ds_239, KeySplitTable_CustomDs38	@ marimba
	voice_keysplit voicegroup_custom_ds_240, KeySplitTable_CustomDs39	@ xylophone
	voice_keysplit voicegroup_custom_ds_241, KeySplitTable_CustomDs25	@ tubular bell
	voice_keysplit voicegroup_custom_ds_242, KeySplitTable_CustomDs36	@ glockenspiel
	voice_keysplit voicegroup_custom_ds_243, KeySplitTable_CustomDs38	@ music box
	voice_keysplit voicegroup_custom_ds_244, KeySplitTable_CustomDs40	@ drawbar organ
	voice_keysplit voicegroup_custom_ds_245, KeySplitTable_CustomDs40	@ jazz organ
	voice_keysplit voicegroup_custom_ds_246, KeySplitTable_CustomDs40	@ accordion
	voice_keysplit voicegroup_custom_ds_247, KeySplitTable_CustomDs41	@ nylon guitar
	voice_keysplit voicegroup_custom_ds_248, KeySplitTable_CustomDs41	@ martin guitar
	voice_keysplit voicegroup_custom_ds_249, KeySplitTable_CustomDs32	@ distortion guitar 1
	voice_keysplit voicegroup_custom_ds_250, KeySplitTable_CustomDs32	@ distortion guitar 2
	voice_keysplit voicegroup_custom_ds_251, KeySplitTable_CustomDs41	@ clean guitar
	voice_keysplit voicegroup_custom_ds_252, KeySplitTable_CustomDs42	@ upright bass
	voice_keysplit voicegroup_custom_ds_253, KeySplitTable_CustomDs43	@ fingered bass
	voice_directsound 60, 0, DirectSoundWaveData_dp_slapbass_c1_16, 255, 0, 255, 197	@ 127/127/127/118/ 64
	voice_keysplit voicegroup_custom_ds_254, KeySplitTable_CustomDs44	@ synth bass
	voice_keysplit voicegroup_custom_ds_255, KeySplitTable_CustomDs45	@ strings
	voice_keysplit voicegroup_custom_ds_256, KeySplitTable_CustomDs46	@ violin
	voice_keysplit voicegroup_custom_ds_257, KeySplitTable_CustomDs47	@ cello
	voice_keysplit voicegroup_custom_ds_258, KeySplitTable_CustomDs48	@ pizzicato
	voice_keysplit voicegroup_custom_ds_259, KeySplitTable_CustomDs40	@ harp
	voice_keysplit voicegroup_custom_ds_260, KeySplitTable_CustomDs40	@ timpani
	voice_keysplit voicegroup_custom_ds_261, KeySplitTable_CustomDs39	@ trumpets
	voice_keysplit voicegroup_custom_ds_262, KeySplitTable_CustomDs47	@ trombones
	voice_keysplit voicegroup_custom_ds_263, KeySplitTable_CustomDs49	@ french horn solo
	voice_keysplit voicegroup_custom_ds_264, KeySplitTable_CustomDs50	@ french horns
	voice_keysplit voicegroup_custom_ds_265, KeySplitTable_CustomDs51	@ oboe
	voice_keysplit voicegroup_custom_ds_266, KeySplitTable_CustomDs52	@ clarinet
	voice_keysplit voicegroup_custom_ds_267, KeySplitTable_CustomDs53	@ flute
	voice_keysplit voicegroup_custom_ds_268, KeySplitTable_CustomDs54	@ bassoon
	voice_keysplit voicegroup_custom_ds_269, KeySplitTable_CustomDs55	@ orchestra hit
	voice_keysplit voicegroup_custom_ds_270, KeySplitTable_CustomDs38	@ square wave
	voice_keysplit_all voicegroup_custom_ds_230				@ drums
	voice_keysplit_all voicegroup_custom_ds_231				@ taiko drums
	voice_directsound 60, 0, DirectSoundWaveData_dp_woodbass_d3_16, 255, 251, 0, 178	@ 127/ 60/  1/120/ 64
	voice_keysplit voicegroup_custom_ds_271, KeySplitTable_CustomDs56	@ koto
	voice_directsound 60, 0, DirectSoundWaveData_puresquare_50, 255, 242, 40, 197	@ 126/100/ 50/118/ 64
	voice_directsound 60, 0, DirectSoundWaveData_sc88pro_wind, 67, 243, 155, 225	@  99/ 99/ 99/110/ 64
	voice_directsound 60, 0, DirectSoundWaveData_dp_explosion, 67, 255, 0, 246	@  99/ 10/  0/ 80/ 64
	voice_directsound 60, 0, DirectSoundWaveData_sc88pro_square_wave, 255, 250, 0, 178	@ 127/ 70/  0/120/ 64
	voice_directsound 60, 0, DirectSoundWaveData_sc88pro_bubbles, 255, 0, 255, 0	@ 125/127/127/127/ 64
	voice_directsound 60, 0, DirectSoundWaveData_puresquare_50, 255, 242, 25, 0	@ 126/100/ 40/127/ 64
	voice_directsound 60, 0, DirectSoundWaveData_puresquare_50, 255, 252, 0, 48	@ 127/ 50/  0/125/ 64
	voice_directsound 60, 0, DirectSoundWaveData_puresquare_50, 255, 250, 0, 225	@ 127/ 70/  0/110/ 64
	voice_directsound 60, 0, DirectSoundWaveData_puresquare_50, 255, 242, 101, 225	@ 124/100/ 80/110/ 64
	voice_directsound 60, 0, DirectSoundWaveData_puresquare_50, 255, 242, 101, 178	@ 124/100/ 80/120/ 64
	voice_directsound 60, 0, DirectSoundWaveData_purenoise, 81, 0, 57, 178	@ 110/127/ 60/120/ 64
	voice_directsound 60, 0, DirectSoundWaveData_purenoise, 255, 242, 0, 178	@ 125/100/  0/120/ 64
@	voice_directsound 60, 0, DirectSoundWaveData_dp_whistle_c5_16, 255, 246, 78, 192	@ remaining voices wrap around
@	voice_directsound 60, 0, DirectSoundWaveData_dp_reverscyn_16, 255, 0, 255, 16		@ to the next voice group, so
@	voice_directsound 60, 0, DirectSoundWaveData_dp_org5_c3_16, 255, 167, 235, 171		@ have some dittos
@	voice_directsound 60, 0, DirectSoundWaveData_puresquare_37, 80, 234, 191, 220
@	voice_directsound 60, 0, DirectSoundWaveData_puresquare_12, 80, 234, 191, 220
@	voice_directsound 60, 0, DirectSoundWaveData_dp_orchhitmajor60, 255, 197, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_dp_orchhitminor60, 255, 197, 255, 171
@	voice_keysplit_all voicegroup_custom_ds_232				@ synth kick+snare
@	voice_keysplit voicegroup_custom_ds_216, KeySplitTable_CustomDs27	@ DPPt timpani
@	voice_directsound 60, 0, DirectSoundWaveData_dp_synbass1_c2_16, 255, 42, 255, 192
@	voice_directsound 60, 0, DirectSoundWaveData_dp_synbass2_c1_16, 255, 0, 255, 220
@	voice_directsound 60, 0, DirectSoundWaveData_dp_sawtoothlead60, 255, 197, 255, 171
@	voice_keysplit voicegroup_custom_ds_272, KeySplitTable_CustomDs57	@ shamisen
@	voice_directsound 60, 0, DirectSoundWaveData_hg_hyoshigi, 255, 0, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_hg_kodaiko, 255, 0, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_hg_tsuzumi, 255, 0, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_hg_jinglebell, 255, 0, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_hg_hoohclap, 255, 0, 255, 0
@	voice_directsound 60, 0, DirectSoundWaveData_dp_tenorchoir48, 255, 197, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_dp_sopranochoir60, 255, 197, 255, 171
@	voice_directsound 60, 0, DirectSoundWaveData_hg_choirc5, 255, 197, 255, 171 @ 1 octave too low
@	voice_directsound 60, 0, DirectSoundWaveData_dp_reverscyn_16, 255, 197, 255, 171 @ 1 octave too high
@	voice_directsound 60, 0, DirectSoundWaveData_dp_spearpillarwind60, 255, 0, 255, 32
@	voice_directsound 60, 0, DirectSoundWaveData_dp_altosax_c3_16, 255, 216, 252, 192
@	voice_directsound 60, 0, DirectSoundWaveData_dp_synthsnare, 255, 0, 255, 171
@	voice_keysplit voicegroup_custom_ds_273, KeySplitTable_CustomDs58	@ piano (national park)
@	voice_directsound 60, 0, DirectSoundWaveData_dp_tom1_16, 255, 0, 255, 32
@	voice_keysplit voicegroup_custom_ds_219, KeySplitTable_CustomDs29	@ dp trumpets (arceus)
@	voice_keysplit voicegroup_custom_ds_220, KeySplitTable_CustomDs30	@ dp trombone (arceus)
