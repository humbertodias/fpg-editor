// Catch the falling lights. Move with the arrows. Escape quits.
program catch_lights;
import "mod_video";
import "mod_draw";
import "mod_key";
import "mod_map";
import "mod_rand";
import "mod_screen";
import "mod_text";
global
    int paddle = 160;
    int light_x = 160;
    int light_y = 12;
    int speed = 4;
    int score;
    int lives = 3;
begin
    set_mode(320, 240, 16);
    set_fps(30, 0);
    drawing_map(0, 0);
    set_text_color(rgb(230, 245, 255));
    while (!key(_esc))
        if (key(_left) && paddle > 24) paddle -= 6; end
        if (key(_right) && paddle < 296) paddle += 6; end
        if (lives > 0)
            light_y += speed;
            if (light_y >= 212)
                if (light_x >= paddle-22 && light_x <= paddle+22)
                    score++;
                    if (speed < 10) speed++; end
                else
                    lives--;
                end
                light_x = rand(14, 306);
                light_y = 20;
            end
        elseif (key(_space))
            score = 0;
            speed = 4;
            lives = 3;
        end
        clear_screen();
        delete_text(ALL_TEXT);
        drawing_color(rgb(14, 24, 45));
        draw_box(0, 0, 319, 239);
        drawing_color(rgb(87, 220, 214));
        draw_box(paddle-22, 216, paddle+22, 221);
        drawing_color(rgb(255, 195, 60));
        draw_fcircle(light_x, light_y, 5);
        write(0, 12, 10, ALIGN_TOP_LEFT, "Score " + score);
        write(0, 308, 10, ALIGN_TOP_RIGHT, "Lives " + lives);
        if (lives == 0)
            write(0, 160, 120, ALIGN_CENTER, "Game over - SPACE to restart");
        end
        frame;
    end
end
