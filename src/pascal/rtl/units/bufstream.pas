unit BufStream;
interface
uses Classes, SysUtils;
const DefaultBufferCapacity: Integer = 16;
type
  TBufStream = class(TOwnerStream)
  private
    FData: TBytes;
    FUsed, FOffset: Integer;
    FPosition: Int64;
    procedure SetCapacity(Value: Integer);
    function GetCapacity: Integer;
    function GetBuffer: Pointer;
  protected
    function GetSize: Int64; override;
    function GetPosition: Int64; override;
    procedure FillBuffer; virtual;
    procedure FlushBuffer; virtual;
  public
    constructor Create(ASource: TStream); overload;
    constructor Create(ASource: TStream; ACapacity: Integer); overload;
    property Buffer: Pointer read GetBuffer;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property BufferSize: Integer read FUsed;
    property BufferPos: Integer read FOffset;
  end;

  TReadBufStream = class(TBufStream)
  private
    function Consume(Dest: PByte; Count: Int64): Int64;
  public
    function Read(var Buffer; Count: Integer): Integer; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
  end;

  TWriteBufStream = class(TBufStream)
  public
    destructor Destroy; override;
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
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
constructor TBufStream.Create(ASource: TStream);
begin Create(ASource,DefaultBufferCapacity * 1024) end;
constructor TBufStream.Create(ASource: TStream; ACapacity: Integer);
begin
  inherited Create(ASource);
  if ASource = nil then raise EStreamError.Create('Missing source stream');
  SetCapacity(ACapacity)
end;
procedure TBufStream.SetCapacity(Value: Integer);
begin
  if (Value <= 0) or (Value < FUsed) then raise EStreamError.Create('Buffer too small');
  SetLength(FData,Value)
end;
function TBufStream.GetCapacity: Integer;
begin Result := Length(FData) end;
function TBufStream.GetBuffer: Pointer;
begin Result := Pointer(FData) end;
function TBufStream.GetPosition: Int64;
begin Result := FPosition end;
function TBufStream.GetSize: Int64;
begin Result := FSource.Size end;
procedure TBufStream.FillBuffer;
var N: Integer;
begin
  N := FSource.Read(FData[0],Length(FData));
  if N < 0 then raise EReadError.Create('Cannot fill input buffer');
  FUsed := N;
  FOffset := 0
end;
procedure TBufStream.FlushBuffer;
var N: Integer;
begin
  while FOffset < FUsed do begin
    N := FSource.Write(FData[FOffset],FUsed-FOffset);
    if N <= 0 then raise EWriteError.Create('Cannot flush output buffer');
    Inc(FOffset,N)
  end;
  FUsed := 0;
  FOffset := 0
end;

function TReadBufStream.Consume(Dest: PByte; Count: Int64): Int64;
var N: Integer;
begin
  Result := 0;
  while Result < Count do begin
    if FOffset = FUsed then FillBuffer;
    N := FUsed - FOffset;
    if N = 0 then Break;
    if N > Count - Result then N := Count - Result;
    if Dest <> nil then Move(FData[FOffset],Dest[Result],N);
    Inc(FOffset,N);
    Inc(FPosition,N);
    Inc(Result,N)
  end
end;
function TReadBufStream.Read(var Buffer; Count: Integer): Integer;
begin Result := Consume(@Buffer,Count) end;
function TReadBufStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
var Skip: Int64;
begin
  if (Origin = soEnd) or (Offset < 0) then raise EStreamError.Create('Invalid seek');
  Skip := Offset;
  if Origin = soBeginning then Dec(Skip,FPosition);
  if Skip < 0 then raise EStreamError.Create('Cannot seek backwards');
  if Consume(nil,Skip) <> Skip then raise EReadError.Create('Unexpected end of stream');
  Result := FPosition
end;

destructor TWriteBufStream.Destroy;
begin try FlushBuffer finally inherited Destroy end end;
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
