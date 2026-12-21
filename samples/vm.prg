program checkpoint;
import "mod_say";
import "mod_rand";
import "mod_time";
function int twice(int points)
begin
    return points * 2;
end
process display(int score)
private
    int result;
    string label;
    int tick;
    int roll;
begin
    tick = get_timer();
    roll = rand(1, 99999);
    label = "total";
    result = twice(score);
    say(result);
end
begin
    display(21);
end
