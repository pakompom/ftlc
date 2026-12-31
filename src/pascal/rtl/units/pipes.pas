unit Pipes;
interface
uses Classes, SysUtils;
type
  EPipeError = class(EStreamError) end;
  EPipeSeek = class(EPipeError) end;
  EPipeCreation = class(EPipeError) end;
  TInputPipeStream = class(THandleStream)
  private
    FPosition: Int64;
    FPending: TBytes;
    FRead,FUsed: Integer;
    function GetNumBytesAvailable: Cardinal;
  protected
    function GetPosition: Int64; override;
    function ReadAhead: Boolean;
  public
    destructor Destroy; override;
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override;
    property NumBytesAvailable: Cardinal read GetNumBytesAvailable;
  end;
  TOutputPipeStream = class(THandleStream)
  private
    FDontClose: Boolean;
  public
    destructor Destroy; override;
    function Read(var Buffer; Count: Integer): Integer; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override;
    property DontClose: Boolean read FDontClose write FDontClose;
  end;

function CreatePipeHandles(var InHandle,OutHandle: THandle; APipeBufferSize: Cardinal = 1024): Boolean;
procedure CreatePipeStreams(var InPipe: TInputPipeStream; var OutPipe: TOutputPipeStream;
                            APipeBufferSize: Cardinal = 1024);

implementation
function OpenPipe(var Reader,Writer: THandle): Boolean; external name 'ps_pipe';
function Available(Handle: THandle): Integer; external name 'ps_pipe_available';

function CreatePipeHandles(var InHandle,OutHandle: THandle; APipeBufferSize: Cardinal): Boolean;
begin Result := OpenPipe(InHandle,OutHandle) end;
procedure CreatePipeStreams(var InPipe: TInputPipeStream; var OutPipe: TOutputPipeStream; APipeBufferSize: Cardinal);
var R,W: THandle;
begin
  if not CreatePipeHandles(R,W,APipeBufferSize) then raise EPipeCreation.Create('Cannot create pipe');
  try
    try InPipe := TInputPipeStream.Create(R)
    except FileClose(R); raise end;
    try OutPipe := TOutputPipeStream.Create(W)
    except InPipe.Free; raise end
  except
    FileClose(W);
    raise
  end
end;
destructor TInputPipeStream.Destroy;
begin FileClose(Handle); inherited Destroy end;
function TInputPipeStream.GetPosition: Int64;
begin Result := FPosition end;
function TInputPipeStream.GetNumBytesAvailable: Cardinal;
begin Result := FUsed-FRead + Available(Handle) end;

{ WaitOnExit drains both output pipes before waiting for a child to finish. }
function TInputPipeStream.ReadAhead: Boolean;
var N: Integer;
begin
  if Available(Handle) = 0 then Exit(False);
  { A timed wait can alternate with partial reads. Reuse consumed space
    once more than half the buffer is free. }
  if (FUsed = Length(FPending)) and (FRead > FUsed div 2) then begin
    Dec(FUsed,FRead);
    Move(FPending[FRead],FPending[0],FUsed);
    FRead := 0
  end;
  if FUsed = Length(FPending) then begin
    if FUsed > (High(Integer)-8192) div 2 then raise EPipeError.Create('Too much pipe data');
    SetLength(FPending,FUsed*2+8192)
  end;
  N := inherited Read(FPending[FUsed],Length(FPending)-FUsed);
  Inc(FUsed,N);
  Result := N > 0
end;
function TInputPipeStream.Read(var Buffer; Count: Integer): Integer;
begin
  if Count <= 0 then Exit(0);
  if FRead = FUsed then Result := inherited Read(Buffer,Count)
  else begin
    Result := FUsed-FRead;
    if Result > Count then Result := Count;
    Move(FPending[FRead],Buffer,Result);
    Inc(FRead,Result);
    if FRead = FUsed then begin
      FRead := 0;
      FUsed := 0;
      FPending := nil
    end
  end;
  Inc(FPosition,Result)
end;
function TInputPipeStream.Write(const Buffer; Count: Integer): Integer;
begin raise EWriteError.Create('Cannot write to input pipe') end;
function TInputPipeStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
var Target: Int64; Buf: array[0..4095] of Byte; N: Integer;
begin
  Target := Offset;
  if Origin = soCurrent then Inc(Target,FPosition);
  if (Origin = soEnd) or (Target < FPosition) then raise EPipeSeek.Create('Invalid pipe seek');
  while Target > FPosition do begin
    N := SizeOf(Buf);
    if Target-FPosition < N then N := Target-FPosition;
    if Read(Buf,N) = 0 then Break
  end;
  Result := FPosition
end;
destructor TOutputPipeStream.Destroy;
begin if not FDontClose then FileClose(Handle); inherited Destroy end;
function TOutputPipeStream.Read(var Buffer; Count: Integer): Integer;
begin raise EReadError.Create('Cannot read from output pipe') end;
function TOutputPipeStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin raise EPipeSeek.Create('Invalid pipe seek') end;
end.
