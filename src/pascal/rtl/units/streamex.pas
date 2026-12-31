unit StreamEx;
interface
uses Classes;

type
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
