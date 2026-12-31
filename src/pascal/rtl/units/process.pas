unit Process;
interface
uses Classes, SysUtils, Pipes;

type
  EProcess = class(Exception) end;
  TProcessOption = (poRunSuspended,poWaitOnExit,poUsePipes,poStderrToOutput,
                    poNoConsole,poNewConsole,poDefaultErrorMode,poNewProcessGroup,
                    poDebugProcess,poDebugOnlyThisProcess,poDetached,poPassInput,poRunIdle);
  TProcessOptions = set of TProcessOption;
  TProcess = class(TComponent)
  private
    FExecutable,FDirectory: string;
    FParameters: TStrings;
    FOptions: TProcessOptions;
    FInput: TOutputPipeStream;
    FOutput,FError: TInputPipeStream;
    FPID,FStatus: Integer;
    FRunning: Boolean;
    function GetRunning: Boolean;
    function GetExitStatus: Integer;
    function GetExitCode: Integer;
    procedure SetActive(Value: Boolean);
    procedure SetParameters(Value: TStrings);
  public
    constructor Create(AOwner: TComponent); override;
    destructor Destroy; override;
    procedure Execute; virtual;
    procedure CloseInput; virtual;
    procedure CloseOutput; virtual;
    procedure CloseStderr; virtual;
    function Terminate(ExitCode: Integer): Boolean; virtual;
    function WaitOnExit: Boolean; overload;
    function WaitOnExit(Timeout: Cardinal): Boolean; overload;
    property ProcessID: Integer read FPID;
    property Input: TOutputPipeStream read FInput;
    property Output: TInputPipeStream read FOutput;
    property Stderr: TInputPipeStream read FError;
    property ExitStatus: Integer read GetExitStatus;
    property ExitCode: Integer read GetExitCode;
    property Active: Boolean read GetRunning write SetActive;
    property Executable: string read FExecutable write FExecutable;
    property Parameters: TStrings read FParameters write SetParameters;
    property CurrentDirectory: string read FDirectory write FDirectory;
    property Options: TProcessOptions read FOptions write FOptions;
    property Running: Boolean read GetRunning;
  end;

function RunCommand(const ExeName: string; const Commands: array of string;
                    out OutputString: string; Options: TProcessOptions = []): Boolean;
function RunCommandInDir(const Dir,ExeName: string; const Commands: array of string;
                         out OutputString: string; Options: TProcessOptions = []): Boolean;

implementation
uses ProcessSupport;

type TChildPipe = class(TInputPipeStream);
function PollPipes(Output,Error,Timeout: Integer): Integer; external name 'ps_pipe_poll';
function SignalProcess(PID,Signal: Integer): Boolean; external name 'ps_signal_process';
procedure DetachProcess(PID: Integer); external name 'ps_detach_process';

constructor TProcess.Create(AOwner: TComponent);
begin
  inherited Create(AOwner);
  FParameters := TStringList.Create
end;
destructor TProcess.Destroy;
begin
  CloseInput; CloseOutput; CloseStderr;
  if GetRunning then DetachProcess(FPID);
  FParameters.Free;
  inherited Destroy
end;
procedure TProcess.CloseInput;
begin FreeAndNil(FInput) end;
procedure TProcess.CloseOutput;
begin FreeAndNil(FOutput) end;
procedure TProcess.CloseStderr;
begin FreeAndNil(FError) end;
procedure TProcess.SetParameters(Value: TStrings);
begin FParameters.Assign(Value) end;
function TProcess.GetRunning: Boolean;
begin
  if FRunning then FRunning := WaitProcess(FPID,FStatus,False) = 0;
  Result := FRunning
end;
function TProcess.GetExitStatus: Integer;
begin if GetRunning then Result := -1 else Result := FStatus end;
function TProcess.GetExitCode: Integer;
begin
  Result := GetExitStatus;
  if (Result and $7F) <> 0 then Result := -1 else Result := (Result shr 8) and $FF
end;
procedure TProcess.SetActive(Value: Boolean);
begin
  if Value = GetRunning then Exit;
  if Value then Execute else Terminate(0)
end;
function TProcess.Terminate(ExitCode: Integer): Boolean;
begin Result := GetRunning and SignalProcess(FPID,15) end;

function ChildReader(var Parent: TOutputPipeStream): THandle;
var Writer: THandle;
begin
  if not CreatePipeHandles(Result,Writer) then raise EPipeCreation.Create('Cannot create input pipe');
  try Parent := TOutputPipeStream.Create(Writer)
  except FileClose(Result); FileClose(Writer); raise end
end;
function ChildWriter(var Parent: TInputPipeStream): THandle;
var Reader: THandle;
begin
  if not CreatePipeHandles(Reader,Result) then raise EPipeCreation.Create('Cannot create output pipe');
  try Parent := TChildPipe.Create(Reader)
  except FileClose(Result); FileClose(Reader); raise end
end;

procedure TProcess.Execute;
var Args: TArguments; I,R,W,E: Integer;
begin
  if GetRunning then raise EProcess.Create('Process is already running');
  if FExecutable = '' then raise EProcess.Create('Missing executable');
  if FOptions * [poRunSuspended,poNewProcessGroup,poDebugProcess,poDebugOnlyThisProcess] <> [] then
    raise EProcess.Create('Unsupported process options');
  CloseInput; CloseOutput; CloseStderr;
  SetLength(Args,FParameters.Count);
  for I := 0 to High(Args) do Args[I] := FParameters[I];
  R := -1; W := -1; E := -1;
  try
    if poUsePipes in FOptions then begin
      if not (poPassInput in FOptions) then R := ChildReader(FInput);
      W := ChildWriter(FOutput);
      if not (poStderrToOutput in FOptions) then E := ChildWriter(FError)
    end;
    if poStderrToOutput in FOptions then begin
      if W < 0 then E := 1 else E := W
    end;
    FPID := Spawn(FExecutable,FDirectory,Args,True,R,W,E);
    if FPID <= 0 then raise EProcess.Create('Cannot execute ' + FExecutable + ': ' + SysErrorMessage(-FPID));
    FRunning := True;
    FStatus := 0
  finally
    if R >= 0 then FileClose(R);
    if W >= 0 then FileClose(W);
    if (E > 2) and (E <> W) then FileClose(E);
    if not FRunning then begin CloseInput; CloseOutput; CloseStderr end
  end;
  if poWaitOnExit in FOptions then begin CloseInput; WaitOnExit end
end;

function TProcess.WaitOnExit: Boolean;
begin Result := WaitOnExit(High(Cardinal)) end;
function TProcess.WaitOnExit(Timeout: Cardinal): Boolean;
var Start,Elapsed: QWord; W,E,Events,Delay: Integer;
begin
  Start := GetTickCount64;
  W := -1; E := -1;
  if FOutput <> nil then W := FOutput.Handle;
  if FError <> nil then E := FError.Handle;
  while GetRunning do begin
    if (W < 0) and (E < 0) and (Timeout = High(Cardinal)) then begin
      FRunning := False;
      if WaitProcess(FPID,FStatus,True) < 0 then RaiseLastOSError;
      Break
    end;
    Delay := 50;
    if Timeout <> High(Cardinal) then begin
      Elapsed := GetTickCount64-Start;
      if Elapsed >= Timeout then Exit(False);
      if Timeout-Elapsed < Delay then Delay := Timeout-Elapsed
    end;
    Events := PollPipes(W,E,Delay);
    if Events < 0 then RaiseLastOSError;
    if (Events and 1 <> 0) and not TChildPipe(FOutput).ReadAhead then W := -1;
    if (Events and 2 <> 0) and not TChildPipe(FError).ReadAhead then E := -1
  end;
  Result := True
end;

function RunCommandInDir(const Dir,ExeName: string; const Commands: array of string;
                         out OutputString: string; Options: TProcessOptions): Boolean;
var P: TProcess; I: Integer;
begin
  OutputString := '';
  P := TProcess.Create(nil);
  try
    P.Executable := ExeName;
    P.CurrentDirectory := Dir;
    for I := 0 to High(Commands) do P.Parameters.Add(Commands[I]);
    P.Options := Options + [poUsePipes,poWaitOnExit];
    try P.Execute
    except on EProcess do Exit(False) end;
    SetLength(OutputString,P.Output.NumBytesAvailable);
    if Length(OutputString) > 0 then P.Output.ReadBuffer(OutputString[1],Length(OutputString));
    Result := P.ExitCode = 0
  finally P.Free end
end;
function RunCommand(const ExeName: string; const Commands: array of string;
                    out OutputString: string; Options: TProcessOptions): Boolean;
begin Result := RunCommandInDir('',ExeName,Commands,OutputString,Options) end;
end.
