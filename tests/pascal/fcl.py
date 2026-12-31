"""Small command-line applications and their component, stream and RTTI dependencies."""

from pascal.support import check


def test_application_options(compiler, work):
    source = """
program App;
{$mode objfpc}{$H+}
uses Classes, SysUtils, CustApp;
type
  TTool = class(TCustomApplication)
    procedure DoRun; override;
  end;
procedure TTool.DoRun;
var Args: TStringArray; Message: string; I: Integer;
begin
  if ExeName <> ExpandFileName(System.ParamStr(0)) then Halt(1);
  Message := CheckOptions('qn:', 'quiet name:');
  if Message <> '' then WriteLn(Message)
  else begin
    Args := GetNonOptions('qn:', ['quiet','name:']);
    WriteLn(Title, ' ', HasOption('q','quiet'), ' ', GetOptionValue('n','name'));
    for I := 0 to High(Args) do WriteLn(Args[I])
  end;
  Terminate
end;
begin
  with TTool.Create(nil) do
  try
    Title := 'tool';
    StopOnException := True;
    Initialize;
    Run
  finally Free end
end.
"""
    check(compiler, work, source, "tool TRUE last\nfirst\n-f\n",
          args=['first', '-q', '-n', 'one', '-n', 'last', '--', '-f'])
    check(compiler, work, source, "tool FALSE hello world\nsecond\n",
          args=['--name=hello world', 'second'], flags=['--separate'])
    check(compiler, work, source, "Option at position 1 needs an argument : n\n", args=['-n'])


def test_nonoption_list(compiler, work):
    source = """
program NonOptions;
{$mode objfpc}{$H+}
uses Classes, SysUtils, CustApp;
var Files: TStringList;
begin
  Files := TStringList.Create;
  Files.Add('existing');
  with TCustomApplication.Create(nil) do
  try
    try GetNonOptions('qn:', ['quiet','name:'], Files)
    except on EListError do WriteLn('error') end;
    Write(Files.Text)
  finally Free; Files.Free end
end.
"""
    check(compiler, work, source, "existing\nfirst\nlast\n", args=['first', '-n', 'value', 'last'])
    check(compiler, work, source, "error\nexisting\nfirst\nlast\n",
          args=['first', '-x', 'last'], flags=['--separate'])


def test_option_case(compiler, work):
    check(compiler, work, """
program Options;
{$mode objfpc}{$H+}
uses CustApp;
var IsLong: Boolean;
begin
  with TCustomApplication.Create(nil) do
  try
    CaseSensitiveOptions := False;
    CaseSensitiveShortOptions := True;
    WriteLn(FindOptionIndex('x',IsLong), ' ', IsLong);
    WriteLn(FindOptionIndex('x',IsLong,2), ' ', IsLong);
    WriteLn(FindOptionIndex('name',IsLong), ' ', IsLong);
    WriteLn(GetOptionValue('name'), ' ', CheckOptions('xX',['name:']) = '');
    CaseSensitiveOptions := True;
    WriteLn(HasOption('name'))
  finally Free end
end.
""", "3 FALSE\n-1 FALSE\n2 TRUE\nSam TRUE\nFALSE\n", args=['-X', '--NAME=Sam', '-x'])


def test_component_log(compiler, work):
    check(compiler, work, """
program Events;
{$mode objfpc}{$H+}
uses SysUtils, Classes, EventLog;
type
  TLog = class(TEventLog)
  public
    destructor Destroy; override;
  end;
destructor TLog.Destroy;
begin WriteLn('released'); inherited Destroy end;
var A: TComponent; L: TLog; Lines: TStringList;
begin
  A := TComponent.Create(nil);
  L := TLog.Create(A);
  L.LogType := ltFile;
  L.FileName := 'events.log';
  L.AppendContent := False;
  L.Identification := 'demo';
  L.EventFilter := [etInfo];
  L.Debug('hidden');
  L.Info('hello');
  WriteLn(A.ComponentCount, ' ', A.Components[0] = L, ' ', L.Owner = A);
  A.Free;
  Lines := TStringList.Create;
  Lines.LoadFromFile('events.log');
  WriteLn(Lines.Count, ' ', Pos('hello',Lines[0]) > 0);
  Lines.Free
end.
""", "1 TRUE TRUE\nreleased\n1 TRUE\n")


def test_buffered_input(compiler, work):
    check(compiler, work, """
program Buffered;
{$mode objfpc}{$H+}
uses Classes, BufStream;
var M: TStringStream; B: TReadBufStream; Text: string;
begin
  M := TStringStream.Create('0123456789');
  M.Position := 1;
  B := TReadBufStream.Create(M,3);
  WriteLn(B.ReadByte);
  WriteLn(B.Position, ' ', B.Size, ' ', M.Position, ' ', B.BufferPos, ' ', B.BufferSize);
  B.Seek(2,soBeginning);
  B.Seek(2,soCurrent);
  SetLength(Text,5);
  B.ReadBuffer(Text[1],5);
  WriteLn(Text, ' ', B.Position);
  WriteLn(B.Read(Text[1],1));
  try B.Seek(0,soBeginning) except on EStreamError do WriteLn('backwards') end;
  B.Free;
  M.Free
end.
""", "49\n1 10 4 1 3\n56789 9\n0\nbackwards\n")


def test_buffered_output(compiler, work):
    check(compiler, work, """
program Buffered;
{$mode objfpc}{$H+}
uses Classes, BufStream;
var M: TMemoryStream; B: TWriteBufStream; Text: string;
begin
  M := TMemoryStream.Create;
  B := TWriteBufStream.Create(M,3);
  try
    Text := 'ab'#0'cd';
    B.WriteBuffer(Text[1],Length(Text));
    WriteLn(B.Position, ' ', B.Size, ' ', B.BufferSize, ' ', M.Size)
  finally B.Free end;
  M.Position := 0;
  Text := '';
  SetLength(Text,M.Size);
  M.ReadBuffer(Text[1],M.Size);
  WriteLn(M.Size, ' ', Text = 'ab'#0'cd');
  M.Free
end.
""", "5 3 2 3\n5 TRUE\n")


def test_stream_bytes(compiler, work):
    check(compiler, work, """
program StreamBytes;
{$mode objfpc}{$H+}
uses Classes, SysUtils;
var S: TStream; B: Byte;
begin
  S := TMemoryStream.Create;
  try
    S.WriteByte(0);
    S.WriteByte($FF);
    S.Position := 0;
    WriteLn(S.ReadByte, ' ', S.ReadByte);
    try
      B := S.ReadByte;
      WriteLn(B)
    except
      on EReadError do WriteLn('end of stream')
    end
  finally S.Free end;
  try
    raise ENotImplemented.Create('unsupported')
  except
    on E: ENotImplemented do WriteLn(E.Message)
  end
end.
""", "0 255\nend of stream\nunsupported\n")


def test_enum_metadata(compiler, work):
    files = {'Colors.pas': """
unit Colors;
{$mode objfpc}{$H+}
interface
uses TypInfo;
type TColor = (Red, DarkGreen, Blue);
function ColorInfo: PTypeInfo;
implementation
function ColorInfo: PTypeInfo;
begin Result := TypeInfo(TColor) end;
end.
"""}
    source = """
program Metadata;
{$mode objfpc}{$H+}
uses TypInfo, Colors;
var Info: PTypeInfo;
begin
  Info := ColorInfo;
  WriteLn(Info = TypeInfo(TColor), ' ', GetEnumName(Info, Ord(DarkGreen)));
  WriteLn(GetEnumValue(Info, 'DARKgreen'), ' ', GetEnumValue(Info, 'dark'));
  WriteLn(GetEnumName(TypeInfo(Boolean), 1), ' ', GetEnumValue(TypeInfo(Boolean), 'false'))
end.
"""
    for flags in ([], ['--separate']):
        check(compiler, work, source, "TRUE DarkGreen\n1 -1\nTrue 0\n", files=files, flags=flags)


def test_attribute_metadata(compiler, work):
    markers = """
unit Markers;
{$mode objfpc}{$H+}
interface
type
  TAction = (Store, Load);
  TActions = set of TAction;
  TModeAttribute = class(TCustomAttribute)
    Actions: TActions;
    constructor Create(A: TActions);
  end;
  TTagAttribute = class(TCustomAttribute)
    Text: string;
    constructor Create(const S: string); overload;
    constructor Create(N: Integer); overload;
  end;
  TSkipAttribute = class(TCustomAttribute);
implementation
uses SysUtils;
constructor TModeAttribute.Create(A: TActions);
begin inherited Create; Actions := A end;
constructor TTagAttribute.Create(const S: string);
begin inherited Create; Text := S end;
constructor TTagAttribute.Create(N: Integer);
begin inherited Create; Text := IntToStr(N) end;
end.
"""
    items = """
unit Items;
{$mode objfpc}{$H+}{$M+}
{$modeswitch advancedrecords}
{$modeswitch prefixedattributes}
interface
uses Markers;
{$RTTI EXPLICIT PROPERTIES([vcPublic,vcPublished]) FIELDS([vcPrivate,vcPublic])}
type
  [TMode([Store, Load])]
  TEntry = class
  private
    [TSkip]
    FKey: Integer;
  published
    [TTag('renamed'), TMode([Load])]
    property Key: Integer read FKey write FKey;
  end;
  [TTag(42)]
  TRow = record
    [TSkip]
    [TTagAttribute('value')]
    Value: string;
  end;
implementation
end.
"""
    source = """
program Inspect;
{$mode objfpc}{$H+}
uses Rtti, Markers, Items;
var Context: TRttiContext; T: TRttiType; A: TCustomAttribute;
begin
  Context := TRttiContext.Create(False);
  T := Context.GetType(TEntry);
  WriteLn(Load in TModeAttribute(T.GetAttribute(TModeAttribute)).Actions);
  WriteLn(T.GetField('FKey').HasAttribute(TSkipAttribute));
  for A in T.GetProperty('Key').GetAttributes do
    if A is TTagAttribute then WriteLn(TTagAttribute(A).Text)
    else WriteLn(Store in TModeAttribute(A).Actions);
  T := Context.GetType(TypeInfo(TRow));
  WriteLn(TTagAttribute(T.GetAttribute(TTagAttribute)).Text);
  for A in T.GetField('Value').GetAttributes do
    if A is TTagAttribute then WriteLn(TTagAttribute(A).Text)
    else WriteLn(A.ClassName);
  Context.Free
end.
"""
    files = {"Markers.pas": markers, "Items.pas": items}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "TRUE\nTRUE\nrenamed\nFALSE\n42\nTSkipAttribute\nvalue\n", files=files, flags=flags)
