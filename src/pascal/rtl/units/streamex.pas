unit StreamEx;
interface
uses Classes;

type
  TTextReader = class
  protected
    function IsEof: Boolean; virtual; abstract;
  public
    procedure Reset; virtual; abstract;
    procedure Close; virtual; abstract;
    procedure ReadLine(out Line: AnsiString); overload; virtual; abstract;
    function ReadLine: AnsiString; overload;
    property Eof: Boolean read IsEof;
    property EndOfStream: Boolean read IsEof;
  end;

  TStreamReader = class(TTextReader)
  private
    FStream: TStream;
    FBuffer: array of AnsiChar;
    FNext, FCount: Integer;
    FOwnsStream, FClosed: Boolean;
  protected
    function IsEof: Boolean; override;
  public
    constructor Create(Stream: TStream); overload;
    constructor Create(Stream: TStream; BufferSize: Integer; Owns: Boolean); overload;
    constructor Create(const FileName: string); overload;
    destructor Destroy; override;
    procedure Reset; override;
    procedure Close; override;
    procedure ReadLine(out Line: AnsiString); overload; override;
    property BaseStream: TStream read FStream;
    property OwnsStream: Boolean read FOwnsStream write FOwnsStream;
  end;

  TWindowedStream = class(TOwnerStream)
  private
    FStart, FLength, FBase, FOffset: Int64;
    procedure MoveSource(Offset: Int64);
  protected
    function GetSize: Int64; override;
    procedure SetSize(const NewSize: Int64); overload; override;
  public
    constructor Create(Stream: TStream; const WindowSize: Int64; const PositionHere: Int64 = 0);
    function Read(var Buffer; Count: LongInt): LongInt; override;
    function Write(const Buffer; Count: LongInt): LongInt; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override;
  end;

  TStreamHelper = class helper for TStream
    function ReadWordLE: Word; inline;
    function ReadWordBE: Word; inline;
    function ReadDWordLE: DWord; inline;
    function ReadDWordBE: DWord; inline;
    function ReadQWordLE: QWord; inline;
    function ReadQWordBE: QWord; inline;
    function ReadSingle: Single;
    function ReadDouble: Double;
    procedure WriteWordLE(V: Word); inline;
    procedure WriteWordBE(V: Word); inline;
    procedure WriteDWordLE(V: DWord); inline;
    procedure WriteDWordBE(V: DWord); inline;
    procedure WriteQWordLE(V: QWord); inline;
    procedure WriteQWordBE(V: QWord); inline;
    procedure WriteSingle(V: Single);
    procedure WriteDouble(V: Double);
  end;

implementation
uses SysUtils;

constructor TWindowedStream.Create(Stream: TStream; const WindowSize: Int64; const PositionHere: Int64);
begin
  inherited Create(Stream);
  FStart := Stream.Position;
  if (WindowSize < 0) or (FStart < 0) or (FStart > High(Int64) - WindowSize) or
     (PositionHere > High(Int64) - WindowSize) then raise EStreamError.Create('Invalid stream window');
  FBase := PositionHere;
  FLength := WindowSize
end;

function TWindowedStream.GetSize: Int64;
begin Result := FLength end;

procedure TWindowedStream.SetSize(const NewSize: Int64);
begin
  if NewSize <> FLength then raise EWriteError.Create('Cannot resize a stream window')
end;

procedure TWindowedStream.MoveSource(Offset: Int64);
var Target: Int64;
begin
  Target := FStart + Offset;
  if (Source.Position <> Target) and (Source.Seek(Target, soBeginning) <> Target) then InvalidSeek
end;

function TWindowedStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
var Next: Int64;
begin
  case Origin of
    soBeginning: Next := Offset - FBase;
    soCurrent: Next := FOffset + Offset;
    soEnd: Next := FLength + Offset
  end;
  if (Next < 0) or (Next > FLength) then raise EReadError.Create('Seek outside stream window');
  if Next <> FOffset then MoveSource(Next);
  FOffset := Next;
  Result := FBase + FOffset
end;

function TWindowedStream.Read(var Buffer; Count: LongInt): LongInt;
begin
  if Count > FLength - FOffset then Count := FLength - FOffset;
  if Count <= 0 then Exit(0);
  MoveSource(FOffset);
  Result := Source.Read(Buffer, Count);
  if Result > 0 then Inc(FOffset, Result)
end;

function TWindowedStream.Write(const Buffer; Count: LongInt): LongInt;
begin
  if Count > FLength - FOffset then raise EWriteError.Create('Write outside stream window');
  if Count <= 0 then Exit(0);
  MoveSource(FOffset);
  Result := Source.Write(Buffer, Count);
  if Result > 0 then Inc(FOffset, Result)
end;

function TTextReader.ReadLine: AnsiString;
begin ReadLine(Result) end;

constructor TStreamReader.Create(Stream: TStream);
begin Create(Stream, 4096, False) end;

constructor TStreamReader.Create(const FileName: string);
begin Create(TFileStream.Create(FileName, fmOpenRead or fmShareDenyWrite), 4096, True) end;

constructor TStreamReader.Create(Stream: TStream; BufferSize: Integer; Owns: Boolean);
begin
  inherited Create;
  FStream := Stream;
  FOwnsStream := Owns;
  if BufferSize <= 0 then raise EStreamError.Create('Invalid reader buffer size');
  SetLength(FBuffer, BufferSize)
end;

destructor TStreamReader.Destroy;
begin
  Close;
  inherited Destroy
end;

procedure TStreamReader.Close;
begin
  FClosed := True;
  if FOwnsStream then
  begin
    FStream.Free;
    FStream := nil
  end
end;

procedure TStreamReader.Reset;
begin
  if FClosed then Exit;
  FStream.Position := 0;
  FNext := 0;
  FCount := 0
end;

function TStreamReader.IsEof: Boolean;
begin
  if FClosed then Exit(True);
  if FNext = FCount then
  begin
    FNext := 0;
    FCount := FStream.Read(FBuffer[0], Length(FBuffer));
    if FCount < 0 then raise EReadError.Create('Stream read failed')
  end;
  Result := FCount = 0
end;

procedure TStreamReader.ReadLine(out Line: AnsiString);
var First, Count: Integer; Used: SizeInt; Ending: AnsiChar;
begin
  Used := 0;
  while not IsEof do
  begin
    First := FNext;
    while (FNext < FCount) and not (FBuffer[FNext] in [#10, #13]) do Inc(FNext);
    Count := FNext - First;
    if Count > 0 then
    begin
      if Length(Line) < Used + Count then SetLength(Line, 2 * Used + Count);
      Move(FBuffer[First], Line[Used + 1], Count);
      Inc(Used, Count)
    end;
    if FNext < FCount then
    begin
      Ending := FBuffer[FNext];
      Inc(FNext);
      if (Ending = #13) and not IsEof and (FBuffer[FNext] = #10) then Inc(FNext);
      Break
    end
  end;
  SetLength(Line, Used)
end;

function TStreamHelper.ReadWordLE: Word;
begin Result := LEtoN(ReadWord) end;
function TStreamHelper.ReadWordBE: Word;
begin Result := BEtoN(ReadWord) end;
function TStreamHelper.ReadDWordLE: DWord;
begin Result := LEtoN(ReadDWord) end;
function TStreamHelper.ReadDWordBE: DWord;
begin Result := BEtoN(ReadDWord) end;
function TStreamHelper.ReadQWordLE: QWord;
begin Result := LEtoN(ReadQWord) end;
function TStreamHelper.ReadQWordBE: QWord;
begin Result := BEtoN(ReadQWord) end;
function TStreamHelper.ReadSingle: Single;
begin ReadBuffer(Result,SizeOf(Result)) end;
function TStreamHelper.ReadDouble: Double;
begin ReadBuffer(Result,SizeOf(Result)) end;
procedure TStreamHelper.WriteWordLE(V: Word);
begin WriteWord(NtoLE(V)) end;
procedure TStreamHelper.WriteWordBE(V: Word);
begin WriteWord(NtoBE(V)) end;
procedure TStreamHelper.WriteDWordLE(V: DWord);
begin WriteDWord(NtoLE(V)) end;
procedure TStreamHelper.WriteDWordBE(V: DWord);
begin WriteDWord(NtoBE(V)) end;
procedure TStreamHelper.WriteQWordLE(V: QWord);
begin WriteQWord(NtoLE(V)) end;
procedure TStreamHelper.WriteQWordBE(V: QWord);
begin WriteQWord(NtoBE(V)) end;
procedure TStreamHelper.WriteSingle(V: Single);
begin WriteBuffer(V,SizeOf(V)) end;
procedure TStreamHelper.WriteDouble(V: Double);
begin WriteBuffer(V,SizeOf(V)) end;

end.
