program pulse;
import "mod_say";
import "mod_video";
import "mod_map";
import "mod_sound";
import "mod_grproc";
include "src/settings.inc"
private
    tone;
begin
    set_mode(320, 240, 32);
    x = 160;
    y = 120;
    graph = load_png(ICON_PATH);
    sound_init();
    tone = load_wav(TONE_PATH);
    if (graph > 0 && tone >= 0)
        say("PULSE_MEDIA_OK");
    end
    if (play_wav(tone, 0) >= 0)
        say("PULSE_PLAY_OK");
    end
    loop
        angle += 1000;
        frame;
    end
end
