from pascal.support import check, reject


def test_conditional_versions(compiler, work):
    check(compiler, work, """
program VersionGate;
{$mode objfpc}
{$if not defined(FPC_FULLVERSION) or not Defined(FPC_RELEASE)}
  {$fatal missing version macros}
{$elseif FPC_FULLVERSION <> fpc_version * 10000 + FPC_Release * 100 + FPC_Patch}
  {$fatal inconsistent version}
{$elseif (FPC_FULLVERSION >= 030301) and defined(VER3_3_1)}
  const Branch = 1;
{$else}
  const Branch = 2;
{$endif}
begin
  {$if defined(VER3) and defined(VER3_3) and not defined(VER3_2)}
    Write(Branch);
  {$endif}
  {$if FPC_FULLVERSION div 10000 = 3}Write(2);{$endif}
  {$if FPC_FULLVERSION div 100 mod 100 = 3}Write(3);{$endif}
  {$if FPC_FULLVERSION mod 100 = 1}Write(4);{$endif}
  {$undef FPC_RELEASE}
  {$ifndef fpc_release}Write(5);{$endif}
  {$if defined(FPC_RELEASE) and (FPC_RELEASE = 3)}Write(6);{$endif}
end.
""", "12345", flags=("--separate",))


def test_conditional_arithmetic(compiler, work):
    check(compiler, work, """
program Arithmetic;
{$mode delphi}
begin
  {$if 3 + 2 shl 2 * 3 = 27}Write(1);{$endif}
  {$if (-5 div 2 = -2) and (-5 mod 2 = -1)}Write(2);{$endif}
  {$if ($FF shr 4 and 3 = 3) and (not 2 = -3)}Write(3);{$endif}
  {$if (1 shl 63 < 0) and (-1 shr 1 = $7FFFFFFFFFFFFFFF)}Write(4);{$endif}
  {$if (1 shl 64 = 0) and (1 shr -1 = 0)}Write(5);{$endif}
  {$if 5 / 2 = 2.5e0}Write(6);{$endif}
  {$if (FPC_VERSION in [1, 2, 3]) xor (SizeOf(Int32) in [1, 2])}Write(7);{$endif}
  {$if (9223372036854775808 > 0) and ($8000000000000000 < 0)}Write(8);{$endif}
  {$if 1 or (1 div 0 = 0)}Write(9);{$endif}
end.
""", "123456789")


def test_conditional_layout(compiler, work):
    source = """
program Layout;
{$define PackedData}
type TEntry = packed record Tag: Byte; Value: Word end;
{$if defined(PackedData) and (FPC_VERSION >= 3) and (SizeOf(TEntry) <> 3)}
  {$fatal wrong record size}
{$endif}
{$undef PackedData}
begin WriteLn(SizeOf(TEntry)) end.
"""
    check(compiler, work, source, "3\n")
    reject(compiler, work, source.replace("Value: Word", "Value: LongWord"), "wrong record size")


def test_conditional_diagnostics(compiler, work):
    for expr, message in [
        ("FPC_FULLVERSION", "expected Boolean result"),
        ("defined FPC", "expected '('"),
        ("defined()", "expected symbol"),
        ("FPC_VERSION +", "expected operand"),
        ("false and (1 +)", "expected operand"),
        ("true xor 2", "expected Boolean"),
        ("FPC_VERSION div 2.0 = 1", "expected integer operands"),
        ("1 << 2 = 4", "expected 'shl' or 'shr'"),
        ("FPC_RELEASE in [2,2]", "duplicate set element"),
        ("FPC_FULLVERSION div 0 = 0", "division by zero"),
        ("FPC_VERSION mod 0 = 0", "division by zero"),
        ("FPC_MAJOR = 3", "unknown identifier 'FPC_MAJOR'"),
        ("FPC_PATCH = 1", "has no numeric value"),
    ]:
        reject(compiler, work, f"""program Invalid;
{{$undef FPC_PATCH}}{{$define FPC_PATCH}}
{{$if {expr}}}{{$endif}}
begin end.
""", message)
    reject(compiler, work, "program Invalid;\n(*$if\n  FPC_VERSION > Wrong*){$endif}\nbegin end.",
           "main.pas:3:17: error: unknown identifier 'Wrong'")


def test_declared_headers(compiler, work):
    (work / "Values.pas").write_text("unit Values; interface const Number = 42; implementation end.")
    (work / "Guarded.pas").write_text("""unit Guarded;
{$mode objfpc}
{$if declared(RawByteString) or declared(Length)}{$define Early}{$endif}
interface
{$if declared(RawByteString)}
uses Values{$if declared(Number)}, Missing{$endif};
{$endif}
{$if declared(Number) and not defined(Early)}
const Answer = Number;
{$else}
const Answer = 0;
{$endif}
function Value: Integer;
implementation
{$if declared(Answer)}uses SysUtils;{$endif}
function Value: Integer;
begin Result := StrToInt(IntToStr(Answer)) end;
end.""")
    source = """{$if declared(Integer)}{$define Early}{$endif}
program Headers;
{$if declared(UnicodeString)}uses Guarded;{$endif}
begin WriteLn({$ifdef Early}0{$else}Value{$endif}) end."""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42\n", flags=flags)


def test_declared_conditions(compiler, work):
    (work / "Sizes.pas").write_text("""unit Sizes;
{$mode objfpc}
interface
type TReal = Double; TSmall = record A, B: Word end;
const Limit = 5;
{$if sizeof(TReal) = 8}{$define wide}
function Zero(X: TReal): Boolean; {$if sizeof(TReal) = sizeof(Double)}{$ifdef fpc}inline;{$endif}{$endif}
{$else}
this is not Pascal
{$endif}
implementation
function Zero(X: TReal): Boolean;
begin
  {$if sizeof(TSmall) = 4} Result := X = 0
  {$else} Result := {$if Limit > 5} True {$else} False {$endif} {$endif}
end;
{$if declared(Zero) and not declared(Nothing)}
procedure Hidden; begin end;
{$endif}
end.
""")
    source = """program Conditions;
{$mode objfpc}{$modeswitch advancedrecords}
uses Sizes;
type
  TItem = record
    X: Byte;
    {$if Limit in [4, 5]} Y: TReal; {$elseif Limit = 6} Z: Byte; {$else} W: Byte; {$endif}
    procedure Show{$if High(Byte) > 200}(N: Integer; {$if declared(TItem)}S: Integer{$else}T: Integer{$endif}){$endif};
  end;
  TColor = (Red, {$if sizeof(TReal) > 4} Green, {$endif} Blue);
const
  Names: array[0..{$if Limit = 5}1{$else}2{$endif}] of string = ('a', {$if Limit = 5}'b'{$else}'c', 'd'{$endif});
{$if declared(Missing) and (Missing > 3)} broken {$elseif sizeof(TColor) = 4} {$define enumerated} {$endif}
{$if sizeof(TItem) <> 16} {$fatal unexpected layout} {$endif}
procedure TItem.Show(N: Integer; {$if declared(TItem)}S{$else}T{$endif}: Integer); begin WriteLn(N, S) end;
procedure Local;
type T = array[1..3] of Byte;
const {$if sizeof(T) = 3} V = 'three'; {$else} V = 'other'; {$endif}
begin WriteLn(V) end;
var R: TItem;
begin
  R.Y := 2; R.Show(1, 2); Local;
  WriteLn(Ord(Blue), Names[1], Zero(0), {$ifdef enumerated}'!'{$else}'?'{$endif});
  {$if declared(R)} WriteLn('declared') {$endif}
end.
"""
    for flags in ([], ["--separate"]):
        check(compiler, work, source, "12\nthree\n2bTRUE!\ndeclared\n", flags=flags)


def test_condition_errors(compiler, work):
    source = "program Wrong;\ntype T = record A, B: Integer end;\nconst Two = 2;\n%s\nbegin end.\n"
    for text, message in [("{$if sizeof(T) <> 4}{$fatal bad size}{$endif}", "bad size"),
                          ("{$if sizeof(T) = 8}{$message error bad message}{$endif}", "bad message"),
                          ("{$if Unknown > 4}{$endif}", "unknown identifier 'Unknown'"),
                          ("{$if Two}{$endif}", "expected Boolean result"),
                          ("{$if sizeof(T) = 8}", "unterminated conditional")]:
        reject(compiler, work, source % text, message)
    check(compiler, work, source % "{$if sizeof(T) <> 8}{$fatal bad size}{$else}var X: T;{$endif}", "")


def test_undecided_branches(compiler, work):
    # Defer branch effects until the parser resolves the condition.
    source = """program Undecided;
{$mode objfpc}{$H+}
{$define OLD}
type T = Byte; R = record A, B: Integer end;
{$if SizeOf(T) = 2}
  {$H-} {$define LEAK} {$undef OLD} {$warning not shown} {$R missing.res} {$I missing.inc}
  {$if declared(R)}{$fatal nested}{$endif}
{$elseif SizeOf(R) = 8}
  {$define PICKED} {$push}{$H-}{$pop}
{$else}
  {$H-} {$define OTHER}
{$endif}
{$ifdef LEAK} broken {$endif}
{$ifndef PICKED} broken {$else} {$undef PICKED} {$define AGAIN} {$endif}
{$if defined(PICKED) or not defined(OLD)} broken {$endif}
{$if defined(AGAIN) and (SizeOf(R) = 8)} const Answer = 1; {$else} const Answer = 2; {$endif}
{$if defined(OTHER) and (High(Byte) > 2)} broken {$endif}
{$if defined(NOWHERE) and (High(Byte) > 2)} broken {$endif}
var S: string;
begin
  WriteLn(SizeOf(S), Answer {$ifdef AGAIN}, 'again'{$endif} {$ifdef LEAK}, 'leak'{$endif});
end.
"""
    for flags in (["-Werror"], ["-Werror", "--separate"]):
        check(compiler, work, source, "81again\n", flags=flags)


def test_undecided_switches(compiler, work):
    source = "program Switches;\ntype T = record A, B: Integer end;\n{$if sizeof(T) = 8}%s{$endif}\nbegin end.\n"
    for text, message in [("{$H-}", "switch cannot stay changed"), ("{$push}", "switch cannot stay changed"),
                          ("{$mode delphi}", "mode cannot depend on declarations"),
                          ("{$I missing.inc}", "cannot read include"),
                          ("{$macro on}{$define X := 1}", "macro cannot depend on declarations")]:
        reject(compiler, work, source % text, message)
        check(compiler, work, source.replace("= 8", "= 4") % text, "")
