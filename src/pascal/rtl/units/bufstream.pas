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
end.
