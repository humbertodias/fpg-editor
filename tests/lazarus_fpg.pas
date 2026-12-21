program lazarus_fpg;
{$mode objfpc}{$H+}
uses Interfaces, Forms, Classes, SysUtils, ComCtrls, IntfGraphics, uFPG, uMAPGraphic;

const
  formats: array[0..5] of string = ('f01','fpg','f16','c16','f24','f32');
var
  f: TFpg;
  progress: TProgressBar;
  path: string;
  i,j,k: Integer;
  image: TLazIntfImage;
  output: TFileStream;

procedure Check(ok: Boolean; const field: string);
begin
  if not ok then begin
    WriteLn(StdErr, path, ' failed: ', field);
    Halt(1);
  end;
end;

begin
  Application.Initialize;
  progress := TProgressBar.Create(nil);
  for i := 0 to 5 do
    for j := 0 to 5 do begin
      path := IncludeTrailingPathDelimiter(ParamStr(1)) + formats[i] + '-' + formats[j] + '.fpg';
      f := TFpg.Create;
      Check(f.LoadFromFile(path, progress), 'TFpg.LoadFromFile');
      Check((f.FileFormat = j) and (f.Count = 2), 'format/count');
      Check((f.appName = 'Editor') and (f.appVersion = 'Version'), 'comment');
      Check(f.images[2].Code = 2, 'second record');
      with f.images[1] do begin
        Check((Code = 731) and (Name = 'Hero') and (FPName = 'hero.map'), 'identity');
        Check((Width = 9) and (Height = 2), 'dimensions');
        Check((NCPoints = 2) and (CPoints[0] = 4) and (CPoints[1] = 1)
              and (CPoints[2] = 65535) and (CPoints[3] = 65535), 'control points');
        image := CreateIntfImage;
        Check((image.Colors[0,0].alpha > 0) and (image.Colors[3,0].alpha = 0), 'alpha');
        Check((image.Colors[8,0].alpha > 0) and (image.Colors[1,1].alpha > 0), 'row padding');
        if (i <> 0) and (j <> 0) then
          Check((image.Colors[0,0].red > 60000) and (image.Colors[0,0].blue = 0), 'red');
        image.Free;
      end;
      // Exercise the real writer without TFpg.SaveToFile's modal success dialog.
      begin
        output := TFileStream.Create(path + '.pascal', fmCreate);
        f.saveHeaderToStream(output);
        if j = 1 then begin
          for k := 0 to 767 do f.palette[k] := f.palette[k] shr 2;
          output.WriteBuffer(f.palette, 768);
          output.WriteBuffer(f.gamuts, 576);
        end;
        f.images[1].SaveToStream(output, lmFPG);
        output.Free;
      end;
      f.Free;
    end;
  progress.Free;
  WriteLn('Lazarus loaded all 36 FPG conversion pairs');
end.
