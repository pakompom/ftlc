unit BufStream;
interface
uses Classes, SysUtils;
type
  TWriteBufStream = class(TOwnerStream)
  private
    FData: TBytes;
    FUsed, FSent: Integer;
    FPosition: Int64;
    procedure SetCapacity(Value: Integer);
    function GetCapacity: Integer;
  protected
    function GetSize: Int64; override;
    procedure FlushBuffer; virtual;
  public
    constructor Create(ASource: TStream; ACapacity: Integer = 16384);
    destructor Destroy; override;
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property BufferSize: Integer read FUsed;
    property BufferPos: Integer read FSent;
  end;

  TBufferedFileStream = class(TFileStream)
  private
    FData: TBytes;
    FStart,FPosition,FSize: Int64;
    FUsed: Integer;
    FDirty: Boolean;
  protected
    function GetSize: Int64; override;
    function GetPosition: Int64; override;
    procedure SetSize(const NewSize: Int64); override;
  public
    constructor Create(const FileName: string; Mode: Integer; Rights: Cardinal = &666);
    destructor Destroy; override;
    procedure InitializeCache(const ACacheBlockSize,ACacheBlockCount: Integer);
    procedure Flush;
    function Read(var Buffer; Count: Integer): Integer; override; overload;
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
  end;

implementation
constructor TWriteBufStream.Create(ASource: TStream; ACapacity: Integer);
begin
  inherited Create(ASource);
  if ASource = nil then raise EStreamError.Create('Missing output stream');
  SetCapacity(ACapacity)
end;
destructor TWriteBufStream.Destroy;
begin try FlushBuffer finally inherited Destroy end end;
procedure TWriteBufStream.SetCapacity(Value: Integer);
begin
  if (Value <= 0) or (Value < FUsed) then raise EStreamError.Create('Buffer too small');
  SetLength(FData,Value)
end;
function TWriteBufStream.GetCapacity: Integer;
begin Result := Length(FData) end;
function TWriteBufStream.GetSize: Int64;
begin Result := FSource.Size end;
procedure TWriteBufStream.FlushBuffer;
var N: Integer;
begin
  while FSent < FUsed do begin
    N := FSource.Write(FData[FSent],FUsed-FSent);
    if N <= 0 then raise EWriteError.Create('Cannot flush output buffer');
    Inc(FSent,N)
  end;
  FUsed := 0;
  FSent := 0
end;
function TWriteBufStream.Read(var Buffer; Count: Integer): Integer;
begin raise EReadError.Create('Cannot read from output buffer') end;
function TWriteBufStream.Write(const Buffer; Count: Integer): Integer;
var N: Integer; Data: PByte;
begin
  Data := @Buffer;
  Result := 0;
  while Result < Count do begin
    if FUsed = Length(FData) then FlushBuffer;
    N := Length(FData)-FUsed;
    if Count-Result < N then N := Count-Result;
    Move(Data[Result],FData[FUsed],N);
    Inc(FUsed,N);
    Inc(FPosition,N);
    Inc(Result,N)
  end
end;
function TWriteBufStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  if (Origin <> soCurrent) or (Offset <> 0) then raise EStreamError.Create('Invalid seek');
  Result := FPosition
end;

constructor TBufferedFileStream.Create(const FileName: string; Mode: Integer; Rights: Cardinal);
begin
  inherited Create(FileName,Mode,Rights);
  FSize := inherited Seek(0,soEnd);
  if FSize < 0 then raise EStreamError.Create('Cannot determine file size');
  SetLength(FData,16384)
end;
destructor TBufferedFileStream.Destroy;
begin try Flush finally inherited Destroy end end;

procedure TBufferedFileStream.InitializeCache(const ACacheBlockSize,ACacheBlockCount: Integer);
begin
  if (ACacheBlockSize <= 0) or (ACacheBlockCount <= 0) or
     (ACacheBlockSize > High(Integer) div ACacheBlockCount) then
    raise EStreamError.Create('Invalid file buffer size');
  Flush;
  FUsed := 0;
  SetLength(FData,ACacheBlockSize*ACacheBlockCount)
end;
procedure TBufferedFileStream.Flush;
var N,Sent: Integer;
begin
  if not FDirty then Exit;
  if inherited Seek(FStart,soBeginning) <> FStart then raise EStreamError.Create('Invalid file seek');
  Sent := 0;
  while Sent < FUsed do begin
    N := inherited Write(FData[Sent],FUsed-Sent);
    if N <= 0 then raise EWriteError.Create('Cannot flush file buffer');
    Inc(Sent,N)
  end;
  FDirty := False
end;
function TBufferedFileStream.GetSize: Int64;
begin Result := FSize end;
function TBufferedFileStream.GetPosition: Int64;
begin Result := FPosition end;
procedure TBufferedFileStream.SetSize(const NewSize: Int64);
begin
  Flush;
  inherited SetSize(NewSize);
  FUsed := 0;
  FSize := NewSize
end;
function TBufferedFileStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  Result := Offset;
  case Origin of
    soCurrent: Inc(Result,FPosition);
    soEnd: Inc(Result,FSize)
  end;
  if Result < 0 then raise EStreamError.Create('Invalid file seek');
  FPosition := Result
end;

function TBufferedFileStream.Read(var Buffer; Count: Integer): Integer;
var Data: PByte; Index,N: Integer;
begin
  Data := @Buffer;
  Result := 0;
  while (Result < Count) and (FPosition < FSize) do begin
    if (FPosition < FStart) or (FPosition-FStart >= FUsed) then begin
      Flush;
      if inherited Seek(FPosition,soBeginning) <> FPosition then raise EStreamError.Create('Invalid file seek');
      FStart := FPosition;
      FUsed := inherited Read(FData[0],Length(FData));
      if FUsed <= 0 then Break
    end;
    Index := FPosition-FStart;
    N := FUsed-Index;
    if Count-Result < N then N := Count-Result;
    Move(FData[Index],Data[Result],N);
    Inc(Result,N);
    Inc(FPosition,N)
  end
end;
function TBufferedFileStream.Write(const Buffer; Count: Integer): Integer;
var Data: PByte; Index,N: Integer;
begin
  Data := @Buffer;
  Result := 0;
  while Result < Count do begin
    { Only the bytes supplied by Write may be written back. }
    if not FDirty or (FPosition < FStart) or (FPosition-FStart > FUsed) or
       (FPosition-FStart = Length(FData)) then begin
      Flush;
      FStart := FPosition;
      FUsed := 0
    end;
    Index := FPosition-FStart;
    N := Length(FData)-Index;
    if Count-Result < N then N := Count-Result;
    Move(Data[Result],FData[Index],N);
    FDirty := True;
    if Index+N > FUsed then FUsed := Index+N;
    Inc(Result,N);
    Inc(FPosition,N);
    if FPosition > FSize then FSize := FPosition
  end
end;
end.
