Program FPGsTester;

import "mod_key"
import "mod_screen"
import "mod_wm"
import "mod_video"
import "mod_map"
import "mod_text"
import "mod_proc"

Global
	depth = 32;
	teoricFPS=30;
	id1 =0;
	id8 =0;
	id16 =0;
	id32 =0;
	
// size enlarges the small sample graphics (graph 7 is 9x2 pixels).
process showimage(file,x,y,graph,size)
begin
    while (!key(_esc))
      frame;
    end 
end
	
Begin
  set_title("FPGsTester");
	set_mode(800,600,depth);
	set_fps(teoricFPS,0);
    id1=load_fpg("demo-f01.fpg");
    id8=load_fpg("demo8.fpg");
    id16=load_fpg("demo-f16.fpg");
    id32=load_fpg("demo32.fpg");
    
    write(0,150,100,0,"1bit"); 
    showimage(id1,150,150,7,800); 
    
    write(0,450,100,0,"8bits"); 
    showimage(id8,450,150,2,400); 
    
    write(0,150,300,0,"16bits"); 
    showimage(id16,150,350,7,800); 
    
    write(0,450,300,0,"32bits"); 
    showimage(id32,450,350,2,400);
    while (!key(_esc)) 
		if (key(_f))
            if (full_screen==true)
                full_screen=false;
            else 
                full_screen=true;
            end 
            set_mode(800,600,depth);
            while (key(_f)) 
		      frame;
            end;
        end
        frame;
	end
	let_me_alone();
  // save_fpg(id8,"8bits2.fpg");
end
