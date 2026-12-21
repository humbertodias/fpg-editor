"""Compare visual contacts with BennuGD's own collision scan."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from debug_protocol import field, run_debug

compiler, runtime = (Path(arg).resolve() for arg in sys.argv[1:])
source = """program contacts;
import "mod_video";
import "mod_map";
import "mod_draw";
import "mod_grproc";
global int other, result;
process target()
begin
    x = 100;
    y = 80;
    graph = map_new(16, 16, 32);
    map_clear(0, graph, 0);
    map_put_pixel(0, graph, 9, 8, -1);
    loop
        frame;
    end
end
begin
    set_mode(320, 200, 32);
    graph = map_new(16, 16, 32);
    map_clear(0, graph, 0);
    map_put_pixel(0, graph, 8, 8, -1);
    x = 100;
    y = 80;
    other = target();
    frame;
    result = collision(other);
    x = 101;
    result = collision(other);
    x = 200;
    result = collision(other);
    x = 201;
end
"""
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "main.prg").write_text(source)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    commands = "".join(f"c\t{source.splitlines().index(line)+1}:main.prg\t\n"
                       for line in ("    x = 101;", "    x = 200;", "    x = 201;"))
    output = run_debug(runtime, work, env, commands)
    stops = output.split("@dbg\tE\n")
    assert len(stops) >= 5, output[-500:]
    for i, sampled in enumerate(stops[1:4]):
        scene = sampled.rsplit("@dbg\tVBEGIN", 1)[-1]
        assert scene.count("@dbg\tVSPR\t") == 2, scene[-500:]
        expected = int(i == 1)
        assert f"@dbg\tV\tglobal\tRESULT\t{expected}\n" in scene, scene[-800:]
        assert scene.count("@dbg\tVHIT\t") == expected
        if expected:
            assert field(scene, "VHIT")[2:] == ["101", "80"]
    print("Pixel contacts match COLLISION for sparse masks and separated sprites")

    # Touch and separate without a FRAME between the two assignments.
    end = source.splitlines().index("    x = 201;")+1
    trace = run_debug(runtime, work, env, f"c!0,0~\nc!0,0~\t{end}:main.prg\t\n")
    assert trace.count("@dbg\tVSTOP\t") == 1, trace[-500:]
    before, after = trace.split("@dbg\tVSTOP\t")
    entry = before.rsplit("@dbg\tVPOSE\t", 1)[1]
    leave = after.rsplit("@dbg\tVPOSE\t", 1)[1]
    assert field(entry, "VHIT")[2:] == ["101", "80"]
    assert entry.split("\t")[0] == leave.split("\t")[0]
    assert "@dbg\tVHIT\t" not in leave
    assert "@dbg\tVFRAME\t" not in after
    print("Intra-frame entry, filtered breakpoint and separation passed")

    # Both endpoints are clear. Only the swept mask crosses the single
    # non-transparent pixel, once in each direction.
    game = source[:source.index("    result = collision")] + """    x = 230;
    x = 50;
    y = 81;
    x = 200;
    result = 77;
end
"""
    (work / "main.prg").write_text(game)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                   check=True)
    line = game.splitlines().index("    result = 77;") + 1
    sweep = run_debug(runtime, work, env, f"c!0,0~^\nc!0,0~^\nc!0,0~^\t{line}:main.prg\t\n")
    hits = [row.split("\t")[4:] for row in sweep.splitlines()
            if row.startswith("@dbg\tVSWEEP\t")]
    assert hits == [["101","80","1","130"],["101","80","129","180"]], hits
    assert sweep.count("@dbg\tVSTOP\t")==2
    assert "@dbg\tVHIT\t" not in sweep
    discrete = run_debug(runtime, work, env, f"c!0,0~\t{line}:main.prg\t\n")
    assert "@dbg\tVSWEEP" not in discrete and "@dbg\tVSTOP" not in discrete
    print("Fast crossings, reverse motion, sparse near miss and teleport mode passed")

    # ADVANCE writes X before Y, but the continuous path is diagonal.
    diagonal = game[:game.index("    x = 230;")].replace(
        "    x = 100;\n    y = 80;\n    graph =", "    x = 109;\n    y = 70;\n    graph =")
    diagonal += "    xadvance(45000, 30);\n    result = 77;\nend\n"
    (work / "main.prg").write_text(diagonal)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                   check=True)
    line = diagonal.splitlines().index("    result = 77;")+1
    output = run_debug(runtime, work, env, f"c!0,0~^\t{line}:main.prg\t\n")
    assert field(output,"VSWEEP")[2:4]==["110","70"], output[-500:]
    assert "@dbg\tVSOURCE\tXADVANCE" in output and "@dbg\tVSTOP\t" in output
    print("Diagonal native path passed")

    # No movement: a native map change creates then removes the contact.
    game = source[:source.index("    result = collision")] + """    map_put_pixel(0, graph, 9, 8, -1);
    map_clear(0, graph, 0);
    result = 77;
end
"""
    (work / "main.prg").write_text(game)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                   check=True)
    line = game.splitlines().index("    result = 77;") + 1
    output = run_debug(runtime, work, env, f"c!0,0~^\nc!0,0~^\t{line}:main.prg\t\n")
    assert output.count("@dbg\tVSTOP\t")==1
    assert "@dbg\tVHIT\t" in output.split("@dbg\tVSTOP\t")[0]
    assert "@dbg\tVHIT\t" not in output.rsplit("@dbg\tVSOURCE\tMAP_CLEAR",1)[1]
    stats = {row.split("\t")[3]:row.split("\t")[4:] for row in output.splitlines()
             if row.startswith("@dbg\tVNATIVE\t")}
    assert int(stats["MAP_PUT_PIXEL"][0])==3 and "SET_MODE" in stats, stats
    print("Native call counters and stationary pixel changes passed")

    # Every test has disjoint endpoint masks. Only the intermediate
    # transformation should touch the one-pixel target.
    def transformed(tx, ty, pixel, move, mode="~^"):
        game = source[:source.index("    result = collision")]
        game = game.replace("x = 100;\n    y = 80;", f"x = {tx-1};\n    y = {ty};", 1)
        game = game.replace("graph, 8, 8, -1", f"graph, {pixel}, 8, -1")
        game += f"    {move}\n    result = 77;\nend\n"
        (work / "main.prg").write_text(game)
        subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                       check=True, stdout=subprocess.DEVNULL)
        line = game.splitlines().index("    result = 77;")+1
        output = run_debug(runtime, work, env, f"c!0,0{mode}\t{line}:main.prg\t\n")
        assert "@dbg\tVHIT\t" not in output, move
        return output

    assert "@dbg\tVSWEEP" not in transformed(120,90,8,"x = 140;")
    for tx, ty, pixel, move, mode in [
        (120,90,8,"x = 140;","~^*"),
        (100,74,13,"angle = 180000;","~^"),
        (110,80,13,"size_x = 300;","~^"),
        (110,80,13,"size = 300;","~^"),
    ]:
        output = transformed(tx,ty,pixel,move,mode)
        assert output.count("@dbg\tVSTOP\t")==1, move
        assert field(output,"VSWEEP")[2:4]==[str(tx),str(ty)], move
        assert "@dbg\tVSHAPE\t" in output
        print("Transformed sweep passed",move)

    # The first store hits the sparse target, the second moves away.
    # No PRG statement or FRAME boundary separates those two stores.
    for expression in ("result = x++ + x--;", "xadvance(45000, 2);",
                       "advance(4);", "get_real_point(1, &x, &y);",
                       "get_point(0,graph,1,&x,&y);",
                       "get_point(0,graph,1,&x,&x);",
                       "get_rgb(rgb(101,100,3),&x,&y,&result);"):
        setup = "    angle = 45000;\n" if expression.startswith("advance") else ""
        if expression.startswith("get_point"):
            setup = "    set_point(0, graph, 1, 101, 100);\n"
        if expression.startswith("get_real_point"):
            setup = "    set_point(0, graph, 1, 9, 10);\n"
        game = source[:source.index("    result = collision")] + setup + (
            f"    {expression}\n    result = 42;\n    x = 300;\nend\n")
        target_x = "101"
        if expression.startswith("advance"):
            # Leave room for the rotated center pixel's extra column.
            game = game.replace("graph, 9, 8", "graph, 11, 8")
            target_x = "103"
        (work / "main.prg").write_text(game)
        subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work,
                       check=True)
        line = game.splitlines().index("    result = 42;")+1
        output = run_debug(runtime, work, env, f"c!0,0~\t{line}:main.prg\t\n")
        recent = [row for row in output.splitlines()
                  if row.startswith(("@dbg\tVSPR", "@dbg\tVHIT"))][-6:]
        assert output.count("@dbg\tVSTOP\t") == 1, (expression, recent)
        before, stopped = output.split("@dbg\tVSTOP\t")
        assert int(field(stopped, "B")[1]) == line, (expression, recent)
        assert "@dbg\tVHIT\t" not in stopped
        poses = before.split("@dbg\tVPOSE\t")
        assert field(poses[-2], "VHIT")[2:] == [target_x, "80"], expression
        assert "@dbg\tVHIT\t" not in poses[-1]
        print("Intermediate contact captured:", expression)

    # At 120 FPS a single-frame contact is shorter than the UI refresh.
    game = source[:source.index("    result = collision")] + """    x = 101;
    frame;
    x = 100;
    frame;
    x = 101;
    frame;
    frame;
    x = 100;
    frame;
    x = 101;
    frame;
    x = 200;
    frame;
    x = 204;
end
"""
    game = game.replace("    set_mode", "    set_fps(120, 0);\n    set_mode")
    (work / "main.prg").write_text(game)
    subprocess.run([compiler, "-g", "-o", "game.dcb", "main.prg"], cwd=work, check=True)
    output = run_debug(runtime, work, env, "c!0,0\nc!0,0\nc!0,0\nn\n")
    pauses = [line.split("\t")[2:] for line in output.splitlines()
              if line.startswith("@dbg\tVSTOP\t")]
    assert len(pauses) == 4, pauses
    a, b = pauses[0][1:]
    start = int(pauses[0][0])
    assert a != b and pauses == [[str(start+i), a, b] for i in (0, 2, 5)] + [
        [str(start+6), "0", "0"]], pauses
    end = game.splitlines().index("    x = 204;")+1
    filtered = run_debug(runtime, work, env, f"c!{b},{a}\nc!1,0\t{end}:main.prg\t\n")
    assert filtered.count("@dbg\tVSTOP\t") == 1
    assert field(filtered, "VSTOP") == pauses[0]
    frames = [int(line.split("\t")[2]) for line in filtered.splitlines()
              if line.startswith("@dbg\tVFRAME\t")]
    assert frames == list(range(1, frames[-1]+1)) and frames[-1] >= start+6
    print("Single-frame contact, re-entry, PID filters and frame stepping passed")
