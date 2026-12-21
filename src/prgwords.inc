// BennuGD vocabulary from the Lazarus editor (usynprghl, ubennugdwords,
// ubennugddocs).
static const char PRG_RESERVED_WORDS[] =
    "array begin break byte call case clone const continue debug declare "
    "default dup elif else elseif elsif end float for frame from function "
    "global goto if import include int jmp local loop offset onexit pointer "
    "private process program public repeat return short sizeof step string "
    "struct switch to type until varspace void while word yield";
static const char BENNU_LOCALS[] =
    "x y z graph file angle size size_x size_y flags alpha blendop ctype "
    "cnumber region resolution priority father son bigbro smallbro id reserved "
    "frame_percent";
static const char BENNU_CONSTANTS[] =
    "true false c_screen c_scroll c_m7 all_text all_sound all_processes s_kill "
    "s_wakeup s_sleep s_freeze s_kill_tree s_wakeup_tree s_sleep_tree "
    "s_freeze_tree s_kill_next s_wakeup_next s_sleep_next s_freeze_next "
    "b_clear b_alpha b_opaque _esc _enter _space _tab _backspace _left _right "
    "_up _down _l_shift _r_shift _l_control _r_control _l_alt _r_alt _f1 _f2 "
    "_f3 _f4 _f5 _f6 _f7 _f8 _f9 _f10 _f11 _f12 _a _b _c _d _e _f _g _h _i _j "
    "_k _l _m _n _o _p _q _r _s _t _u _v _w _x _y _z _0 _1 _2 _3 _4 _5 _6 _7 "
    "_8 _9 _c_left _c_right _c_up _c_down mouse timer fps frame_time "
    "scale_mode full_screen focus_status os_id argv argc text_z scroll m7 "
    "joy_state";
static const char BENNU_FUNCTION_DOCS[] =
    "abs acos advance alloc asc asin atan atan2 atof atoi bdf_load "
    "blendop_apply blendop_assign blendop_free blendop_grayscale "
    "blendop_identity blendop_intensity blendop_new blendop_swap blendop_tint "
    "blendop_translucency blur calloc cd cd_drives cd_eject cd_getinfo cd_name "
    "cd_pause cd_play cd_resume cd_status cd_stop center_set chdir chr "
    "clear_screen collision collision_box collision_circle color_find "
    "colors_get colors_set cos crypt_decrypt crypt_del crypt_encrypt crypt_new "
    "delete_draw delete_text dirclose diropen dirread draw_box draw_circle "
    "draw_curve draw_fcircle draw_line draw_rect drawing_alpha drawing_color "
    "drawing_map drawing_stipple drawing_z end_fli exec exists exit fade "
    "fade_music_in fade_music_off fade_off fade_on fclose feof fexists fflush "
    "fget_angle fget_dist fgets file filter find finite flength fli_angle "
    "fli_end fli_flags fli_frame fli_getinfo fli_move fli_params fli_reset "
    "fli_size fli_start fli_z fmove fnt_load fnt_new fnt_save fnt_unload fopen "
    "format fpg_add fpg_del fpg_exists fpg_load fpg_new fpg_save fpg_unload "
    "fputs frame_fli fread free fremove frewind fseek ftell ftime ftoa fwrite "
    "get_angle get_desktop_size get_dist get_distx get_disty get_id "
    "get_joy_position get_modes get_pixel get_real_point get_screen get_status "
    "get_text_color get_timer get_window_pos get_window_size getenv glob "
    "glyph_get glyph_set graphic_info graphic_set grayscale is_playing_song "
    "is_playing_wav isinf isnan itoa join joy_axes joy_buttons joy_getaxis "
    "joy_getball joy_getbutton joy_gethat joy_name joy_numaxes joy_numballs "
    "joy_number joy_numbuttons joy_numhats joy_numjoysticks joy_select key "
    "ksort lcase lcd_about lcd_close lcd_devices lcd_getdepth lcd_getheight "
    "lcd_getnumbuttons lcd_getwidth lcd_init lcd_intversion lcd_open lcd_quit "
    "lcd_readbutton lcd_readbuttons lcd_setbitmap lcd_version len let_me_alone "
    "ln load load_fnt load_fpg load_map load_pcx load_png load_song load_wav "
    "log log2 lpad map_block_copy map_buffer map_clear map_clone map_del "
    "map_exists map_get_pixel map_info map_info_get map_info_set map_load "
    "map_name map_new map_put map_put_pixel map_save map_set_name map_unload "
    "map_xput map_xputnp memcmp memcopy memmove memory_free memory_total "
    "memset memseti memsetw minimize mkdir mode7_start mode7_stop mode_is_ok "
    "move_draw move_scroll move_text move_window near_angle net_about "
    "net_accept net_connect net_disconnect net_disconnectall net_geterror "
    "net_getseparator net_getseparatorlength net_hostname net_incoming_accept "
    "net_init net_inttoip net_intversion net_ipaddress net_iptoint net_listen "
    "net_port net_quit net_recv net_recvfile net_recvgraph net_recvvar "
    "net_resolve net_send net_sendfile net_sendgraph net_sendrn net_sendvar "
    "net_separator net_stat_buffer net_version pal_clone pal_del pal_get "
    "pal_load pal_map_assign pal_map_getid pal_map_remove pal_new pal_refresh "
    "pal_save pal_set pal_unload palette_convert palette_roll pango_render "
    "path_find path_getxy path_wall pause_song pause_wav pcx_load play_song "
    "play_wav png_load png_save point_get point_set pow put put_pixel "
    "put_screen quicksort rand rand_seed realloc regex regex_replace "
    "region_define region_out reserve_channels reset_fli resume_song "
    "resume_wav reverse_stereo rgb rgb_get rgba rgba_get rgbscale rm rmdir "
    "rpad save save_fnt save_fpg save_map save_png say say_fast screen_clear "
    "screen_get screen_put set_channel_volume set_distance set_fps set_icon "
    "set_mode set_music_position set_panning set_position set_song_volume "
    "set_text_color set_title set_wav_volume set_window_pos signal "
    "signal_action sin sort sound_close sound_init split sqrt start_fli "
    "start_scroll stop_scroll stop_song stop_wav strcasecmp strrev substr tan "
    "text_height text_width time trim ttf_load ttf_loadaa ttf_loadx ucase "
    "unload_fnt unload_fpg unload_map unload_song unload_wav wpad_info "
    "wpad_info_bb wpad_is_ready wpad_rumble write write_float write_in_map "
    "write_int write_string write_var xadvance xput xput_screen";
static const char16_t dos[] = {
    0xc7,   0xfc,   0xe9,   0xe2,   0xe4,   0xe0,   0xe5,   0xe7,   0xea,
    0xeb,   0xe8,   0xef,   0xee,   0xec,   0xc4,   0xc5,   0xc9,   0xe6,
    0xc6,   0xf4,   0xf6,   0xf2,   0xfb,   0xf9,   0xff,   0xd6,   0xdc,
    0xf8,   0xa3,   0xd8,   0xd7,   0x192,  0xe1,   0xed,   0xf3,   0xfa,
    0xf1,   0xd1,   0xaa,   0xba,   0xbf,   0xae,   0xac,   0xbd,   0xbc,
    0xa1,   0xab,   0xbb,   0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0xc1,
    0xc2,   0xc0,   0xa9,   0x2563, 0x2551, 0x2557, 0x255d, 0xa2,   0xa5,
    0x2510, 0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0xe3,   0xc3,
    0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0xa4,   0xf0,
    0xd0,   0xca,   0xcb,   0xc8,   0x131,  0xcd,   0xce,   0xcf,   0x2518,
    0x250c, 0x2588, 0x2584, 0xa6,   0xcc,   0x2580, 0xd3,   0xdf,   0xd4,
    0xd2,   0xf5,   0xd5,   0xb5,   0xfe,   0xde,   0xda,   0xdb,   0xd9,
    0xfd,   0xdd,   0xaf,   0xb4,   0xad,   0xb1,   0x2017, 0xbe,   0xb6,
    0xa7,   0xf7,   0xb8,   0xb0,   0xa8,   0xb7,   0xb9,   0xb3,   0xb2,
    0x25a0, 0xa0};
static const char16_t latin9[] = {
    0x80, 0x81,  0x82, 0x83,   0x84, 0x85,  0x86,  0x87,  0x88,  0x89, 0x8a,
    0x8b, 0x8c,  0x8d, 0x8e,   0x8f, 0x90,  0x91,  0x92,  0x93,  0x94, 0x95,
    0x96, 0x97,  0x98, 0x99,   0x9a, 0x9b,  0x9c,  0x9d,  0x9e,  0x9f, 0xa0,
    0xa1, 0xa2,  0xa3, 0x20ac, 0xa5, 0x160, 0xa7,  0x161, 0xa9,  0xaa, 0xab,
    0xac, 0xad,  0xae, 0xaf,   0xb0, 0xb1,  0xb2,  0xb3,  0x17d, 0xb5, 0xb6,
    0xb7, 0x17e, 0xb9, 0xba,   0xbb, 0x152, 0x153, 0x178, 0xbf,  0xc0, 0xc1,
    0xc2, 0xc3,  0xc4, 0xc5,   0xc6, 0xc7,  0xc8,  0xc9,  0xca,  0xcb, 0xcc,
    0xcd, 0xce,  0xcf, 0xd0,   0xd1, 0xd2,  0xd3,  0xd4,  0xd5,  0xd6, 0xd7,
    0xd8, 0xd9,  0xda, 0xdb,   0xdc, 0xdd,  0xde,  0xdf,  0xe0,  0xe1, 0xe2,
    0xe3, 0xe4,  0xe5, 0xe6,   0xe7, 0xe8,  0xe9,  0xea,  0xeb,  0xec, 0xed,
    0xee, 0xef,  0xf0, 0xf1,   0xf2, 0xf3,  0xf4,  0xf5,  0xf6,  0xf7, 0xf8,
    0xf9, 0xfa,  0xfb, 0xfc,   0xfd, 0xfe,  0xff};
