program inspect;
import "mod_say";
type player
 int points;
 int scores[2];
end
global
 player team[1];
 int rounds;
begin
 team[1].scores[2] = 10;
 for(rounds=0;rounds<3;rounds++)
    say(team[1].scores[2]+rounds);
 end
end
