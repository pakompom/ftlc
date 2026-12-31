unit ProcessSupport;
interface
type TArguments = array of string;

function Spawn(const Path,Dir: string; const Args: array of string; Search: Boolean;
               Input,Output,Error: Integer): Integer; external name 'ps_spawn';
function WaitProcess(PID: Integer; var Status: Integer; Block: Boolean): Integer; external name 'ps_wait_process';
function SplitCommand(const S: string): TArguments;

implementation

function SplitCommand(const S: string): TArguments;
var I,Start,Count: Integer; Arg: string; Quoted: Boolean;
begin
  I := 1;
  Count := 0;
  while I <= Length(S) do begin
    while (I <= Length(S)) and (S[I] in [' ',#9]) do Inc(I);
    if I > Length(S) then Break;
    Start := I;
    Quoted := False;
    Arg := '';
    while I <= Length(S) do begin
      if S[I] = '"' then begin
        Arg := Arg + Copy(S,Start,I-Start);
        Start := I+1;
        Quoted := not Quoted
      end else if not Quoted and (S[I] in [' ',#9]) then Break;
      Inc(I)
    end;
    if Count = Length(Result) then SetLength(Result,Count*2+4);
    Result[Count] := Arg + Copy(S,Start,I-Start);
    Inc(Count)
  end;
  SetLength(Result,Count)
end;
end.
