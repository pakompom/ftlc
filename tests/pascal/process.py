"""Program arguments, child status and redirected streams."""

import subprocess

from pascal.support import check

BOTH = ((), ("--separate",))


def test_environment_entries(compiler, work):
    (work / "main.pas").write_text("""
program EnvEntries;
uses SysUtils;
var I: Integer;
begin
  WriteLn(GetEnvironmentVariableCount);
  for I := 1 to GetEnvironmentVariableCount do WriteLn(GetEnvironmentString(I));
  WriteLn(GetEnvironmentString(GetEnvironmentVariableCount+1) = '')
end.
""")
    subprocess.run([compiler, "-O3", "main.pas", "-o", "app"], cwd=work, check=True)
    env = {"FIRST": "a=b", "LAST": ""}
    output = subprocess.check_output([work / "app"], cwd=work, env=env, text=True)
    assert output == "2\nFIRST=a=b\nLAST=\nTRUE\n", output


def test_execute_process(compiler, work):
    source = """
program ExecuteChild;
{$mode objfpc}{$H+}
uses SysUtils;
begin
  if ParamCount > 0 then begin
    if (ParamCount = 3) and (ParamStr(1) = 'a b') and (ParamStr(2) = '') and
       (ParamStr(3) = '$HOME') then Halt(7);
    Halt(19)
  end;
  WriteLn(ExecuteProcess(ParamStr(0), '"a b" "" $HOME'));
  WriteLn(ExecuteProcess(ParamStr(0), ['a b', '', '$HOME']));
  try ExecuteProcess('./missing', [])
  except on E: EOSError do WriteLn(E.ErrorCode) end
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "7\n7\n127\n", flags=flags)


def test_process_pipes(compiler, work):
    source = """
program PipeChildren;
{$mode objfpc}{$H+}
uses SysUtils, Classes, Process, Pipes;
var P: TProcess; S,Exe,Arg: string; L: TStringList; I: Integer;
begin
  if ParamCount > 0 then begin
    if ParamStr(1) = 'echo' then begin
      ReadLn(S);
      WriteLn(S,' ',ParamStr(2));
      Halt(7)
    end;
    if ParamStr(1) = 'flood' then begin
      S := StringOfChar('x',4096);
      for I := 1 to 64 do begin Write(S); Write(StdErr,S) end;
      Halt(0)
    end;
    WriteLn(ParamStr(1));
    Halt(0)
  end;
  Exe := ParamStr(0);
  P := TProcess.Create(nil);
  P.Executable := Exe;
  P.Options := [poUsePipes];
  P.Parameters.Add('echo');
  P.Parameters.Add('a b');
  P.Execute;
  S := 'input' + LineEnding;
  P.Input.WriteBuffer(S[1],Length(S));
  P.CloseInput;
  L := TStringList.Create;
  L.LoadFromStream(P.Output);
  WriteLn(L.Count,' ',L[0]);
  P.WaitOnExit;
  WriteLn(P.Active,' ',P.ExitCode,' ',P.ExitStatus);
  P.Options := [poUsePipes,poWaitOnExit,poStderrToOutput];
  P.Parameters.Clear;
  P.Parameters.Add('$HOME');
  P.Execute;
  L.LoadFromStream(P.Output);
  WriteLn(P.Stderr=nil,' ',L[0]);
  P.Free; L.Free;
  Arg := 'literal *';
  if RunCommand(Exe,Arg,S) then Write(S);
  WriteLn(RunCommand('./missing',[],S));
  WriteLn(RunCommand(Exe,['flood'],S));
  WriteLn(Length(S),' ',S[1],S[Length(S)])
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "1 input a b\nFALSE 7 1792\nTRUE $HOME\nliteral *\n"
              "FALSE\nTRUE\n262144 xx\n", flags=flags)


def test_process_pass_input(compiler, work):
    (work / "main.pas").write_text("""
program PassInput;
{$mode objfpc}{$H+}
uses SysUtils, Classes, Process;
var P: TProcess; S: string;
begin
  if ParamCount > 0 then begin
    ReadLn(S);
    WriteLn(S);
    Halt
  end;
  P := TProcess.Create(nil);
  P.Executable := ParamStr(0);
  P.Parameters.Add('child');
  P.Options := [poUsePipes,poPassInput];
  P.Execute;
  WriteLn(P.Input = nil);
  P.CloseInput;
  P.WaitOnExit;
  SetLength(S,P.Output.NumBytesAvailable);
  if S <> '' then P.Output.ReadBuffer(S[1],Length(S));
  Write(S);
  P.Free
end.
""")
    for flags in BOTH:
        subprocess.run([compiler, "-O3", *flags, "main.pas", "-o", "app"], cwd=work, check=True)
        output = subprocess.check_output([work / "app"], cwd=work, input="parent input\n",
                                         text=True, timeout=10)
        assert output == "TRUE\nparent input\n", output


def test_pipe_partial_reads(compiler, work):
    # Keep one byte unread between waits, as a line reader might do.
    check(compiler, work, """
program StreamPending;
{$mode objfpc}{$H+}
uses SysUtils, Classes, Pipes;
type TReader = class(TInputPipeStream);
var S: TReader; R,W: THandle; Buf: array[0..255] of Byte;
    Before: PtrUInt; I: Integer;
begin
  if not CreatePipeHandles(R,W) then Halt(1);
  S := TReader.Create(R);
  Before := GetFPCHeapStatus.CurrHeapUsed;
  for I := 1 to 1024 do begin
    FillChar(Buf,SizeOf(Buf),Byte(I));
    if FileWrite(W,Buf,SizeOf(Buf)) <> SizeOf(Buf) then Halt(2);
    if not S.ReadAhead then Halt(3);
    if I = 1 then S.ReadBuffer(Buf,255) else begin
      S.ReadBuffer(Buf,256);
      if (Buf[0] <> Byte(I-1)) or (Buf[255] <> Byte(I)) then Halt(4)
    end
  end;
  WriteLn(S.NumBytesAvailable,' ',GetFPCHeapStatus.CurrHeapUsed-Before < 65536);
  S.Free;
  FileClose(W)
end.
""", "1 TRUE\n")
