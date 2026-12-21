function int double_score(int points)
begin
    return points * 2;
end

process show_score(int score)
private
    int total_points;
begin
    total_points = double_score(score);
    say(total_points);
end
