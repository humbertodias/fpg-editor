program reverse_demo;
import "mod_say";
global
    int score;
    int items[2];
begin
    score = 4;
    items[1] = score + 3;
    score *= items[1];
    say(score);
    score++;
end
