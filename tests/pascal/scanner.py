from pascal.support import check, reject


def test_prefixed_attributes(compiler, work):
    source = """
program Markers;
{$mode objfpc}{$modeswitch prefixedattributes}
var Created: Integer;
type
  TMarkAttribute = class(TCustomAttribute)
    constructor Create(N: Integer; Owner: TClass);
  end;
  [TMark(2 + 3, TObject)]
  TBox = class
    FValue: Integer;
    destructor Destroy; override;
    [TMarkAttribute(4, TObject)]
    property Value: Integer read FValue;
  end;
constructor TMarkAttribute.Create(N: Integer; Owner: TClass);
begin Inc(Created) end;
destructor TBox.Destroy;
begin inherited end;
begin WriteLn(TBox.ClassName, ' ', Created) end.
"""
    # Constructors run only when the program requests the metadata.
    check(compiler, work, source, "TBox 0\n")
    reject(compiler, work, source.replace("prefixedattributes}", "prefixedattributes-}"), "attributes require")
    reject(compiler, work, source.replace("2 + 3", "Created"), "expected a constant expression")
    reject(compiler, work, source.replace("TMark(2 + 3, TObject)", "TObject"), "TCustomAttribute descendant")


def test_scanner_literals(compiler, work):
    check(compiler, work, """\ufeffPrOgRaM Literals;
{$MODE DELPHI}
{$IF %101 + &10 + $1D <> 4_2}{$fatal incorrect literal handling in condition}{$ENDIF}
const MixedCase = %101 + &10 + $1D;
      &type = 1 << 3;
begin
  writeln(mIXEDcASE, ' ', &type >> 1);
  writeln('Don''t '#$041A#33);
  writeln(length('A'#0'B'))
end.
""", "42 4\nDon't К!\n3\n")


def test_legacy_string_bytes(compiler, work):
    (work / "labels.inc").write_bytes("('ПРИВЕТ', 'ёж', 'Я')".encode("cp1251"))
    source = """
program Labels;
{$mode objfpc}{$H+}
const Names: array[0..2] of AnsiString = {$I labels.inc};
      Bytes = #$D0#$B0#$CD;
var I, J: Integer;
begin
  for I := Low(Names) to High(Names) do begin
    for J := 1 to Length(Names[I]) do Write(Ord(Names[I][J]), ' ');
    WriteLn
  end;
  WriteLn(Ord('Я'), ' ', Ord(#$FF));
  WriteLn(Length(Bytes), ' ', Low(Bytes), ' ', High(Bytes), ' ', SizeOf(Bytes));
  WriteLn(Low(''), ' ', High(''), ' ', SizeOf(''))
end.
"""
    expected = "207 208 200 194 197 210 \n184 230 \n223 \n1071 255\n3 0 2 3\n0 -1 0\n"
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, flags=flags)
    reject(compiler, work, source, "invalid UTF-8", flags=("-FcUTF8",))
    reject(compiler, work, "{$codepage utf8}" + source, "invalid UTF-8")
    check(compiler, work, """program Strict;
{$mode objfpc}{$codepage utf8}
begin
  WriteLn(Ord(`Я`), ' ', Length('A'#$FF'B'))
end.
""", "1071 3\n")


def test_utf16_code_units(compiler, work):
    source = """
program CodeUnits;
{$mode objfpc}{$H+}
const Codes: array[0..3] of WideChar = (#$D800, #$DFFF, #$D8FC, #$DC04);
var W: UnicodeString; I: Integer;
procedure Kind(C: AnsiChar); overload; begin Write('C') end;
procedure Kind(C: WideChar); overload; begin Write('W') end;
procedure Kind(S: AnsiString); overload; begin Write('A') end;
procedure Kind(S: UnicodeString); overload; begin Write('U') end;
begin
  for I := Low(Codes) to High(Codes) do Write(Ord(Codes[I]), ' ');
  WriteLn(Ord(#$D800));
  W := #$D83C#65#$D83C#$DF0D#$DC00;
  for I := 1 to Length(W) do Write(Ord(W[I]), ' ');
  WriteLn(Length(W));
  Kind(#65); Kind(#$D800); Kind(#$D83C#$DF0D);
  Kind(#$D0#$90); Kind(#$0410); Kind('А');
  WriteLn
end.
"""
    expected = "55296 57343 55548 56324 55296\n55356 65 55356 57101 56320 5\n"
    check(compiler, work, source, expected + "CWUAWW\n", flags=("--separate",))
    # The byte sequence is identical, but the new token binds a different overload.
    source = source.replace("#$D0#$90", "#$0410")
    check(compiler, work, source, expected + "CWUWWW\n", flags=("--separate",))


def test_scanner_spellings(compiler, work):
    # Grow the identifier table after recording the first declaration. Its
    # original spelling can also appear in a case-sensitive string literal.
    declarations = "".join(f"Value{i} = {i};\n" for i in range(512))
    check(compiler, work, f"""
program Spellings;
const ANameLongEnoughForDynamicStorage = 2;
      {declarations}
var n: Integer;
begin
  n := Value40;
  n += anamElongEnoughFORdynamicstorage;
  n += 1;
  writeln(n, ' ', 'ANameLongEnoughForDynamicStorage', ' ', length(#0'A'#0))
end.
""", "43 ANameLongEnoughForDynamicStorage 3\n")


def test_stackframe_switch(compiler, work):
    check(compiler, work, """
program Options;
{$W+}
{$PUSH}{$STACKFRAMES OFF}
{$IFOPT W-}const First = 4;{$ENDIF}
{$POP}
{$IFOPT W+}const Second = 2;{$ENDIF}
{$W-}
begin
  {$IFOPT W-}WriteLn(First, Second){$ENDIF}
end.
""", "42\n")
    reject(compiler, work, "program Test; {$STACKFRAMES MAYBE} begin end.", "expected +, -, ON or OFF")


def test_scanner_include(compiler, work):
    check(compiler, work, """
program Nested;
{$I config.inc}
{$IFDEF Never}
  {$IFDEF NestedInactive}
    {$fatal disabled}
  {$ELSE}
    {$I missing.inc}
  {$ENDIF}
{$ELSEIF Defined(FPC) and Defined(FTLPAS) and not Defined(Off)}
  {$IFOPT Q+}{$fatal overflow setting leaked}{$ENDIF}
{$ELSE}
  {$fatal wrong branch}
{$ENDIF}
begin writeln(Answer) end.
""", "42\n", flags=("-Ficonfig", "-dFeature"), files={
        "config/Config.inc": """// {$DEFINE Off}
{$Q-}{$PUSH}{$Q+}
(*$IFOPT Q+*) {$include 'Nested/values.inc'} (*$ENDIF*)
{$POP}
""",
        "config/Nested/Values.inc": "{$ifdef FEATURE}const Answer = 42;{$endif}",
    })


def test_scanner_unit_symbols(compiler, work):
    check(compiler, work, """
program Scoped;
{$define PrivateInProgram}
{$UNITPATH extras}
uses MIXED;
{$ifdef PrivateInUnit}{$fatal symbol leak}{$endif}
begin writeln(Value) end.
""", "42\n", files={
        "extras/Mixed.pp": """
unit Mixed;
interface
{$ifdef PrivateInProgram}{$fatal symbol leak}{$endif}
{$define PrivateInUnit}
const Value = 42;
implementation
end.
""",
    })


def test_scanner_rtl_mode(compiler, work):
    source = """
program RTLMode;
uses Classes, SysUtils, LocalText;
var S: string; L: TStringList;
begin
  L := TStringList.Create;
  L.Add(StringOfChar('x',300));
  S := L[0];
  WriteLn(Length(L[0]), ' ', Length(S), ' ', UserLength(L[0]));
  L.Free
end.
"""
    files = {"localtext.pas": """
unit LocalText;
interface
function UserLength(const Value: AnsiString): Integer;
implementation
function UserLength(const Value: AnsiString): Integer;
var S: string;
begin
  S := Value;
  UserLength := Length(S)
end;
end.
"""}
    for mode, lengths in [("-Mfpc", "255 255"), ("-Mobjfpc", "255 255"), ("-Mdelphi", "300 300")]:
        check(compiler, work, source, f"300 {lengths}\n", files=files, flags=[mode])


def test_scanner_layout(compiler, work):
    source = """
program Layout;
type
  TEntry = packed record Tag: Byte; Address: Pointer end;
  {$IF SizeOf(TEntry) <> 1 + SizeOf(Pointer)}
    {$fatal unexpected record layout}
  {$ENDIF}
  TIndex = array[0..1] of TEntry;
  {$packset 8}{$packenum 4}
  TFlag = (A, B);
  TFlags = set of TFlag;
begin
  writeln(SizeOf(TIndex) - 2 * SizeOf(Pointer));
  writeln(SizeOf(TFlag), ' ', SizeOf(TFlags))
end.
"""
    check(compiler, work, source, "2\n4 8\n")
    reject(compiler, work, source.replace("1 + SizeOf", "2 + SizeOf"), "unexpected record layout")


def test_conditional_symbol_names(compiler, work):
    check(compiler, work, """
program Symbols;
{$define A}
{$define Legacy(x) x := x + 1}
type T = LongWord;
{$if SizeOf(T) = 4}{$define 32Bit}{$endif}
begin
  {$ifdef A and B}Write('A ');{$endif}
  {$ifdef Legacy)}Write('Legacy ');{$endif}
  {$ifdef 32BIT}Write('32');{$endif}
  {$undef 32Bit}
  {$ifndef 32bit}WriteLn('!');{$endif}
end.
""", "A Legacy 32!\n")


def test_scanner_reject(compiler, work):
    for fragment, message in [
        ("{ comment", "unterminated Pascal comment"),
        ("(* comment", "unterminated Pascal comment"),
        ("{$mode delphi", "unterminated compiler directive"),
        ("(*$ifdef FPC", "unterminated compiler directive"),
        ("{$ifdef Never}", "unterminated conditional"),
        ("{$ifdef )}{$endif}", "expected conditional symbol"),
        ("{$endif}", "unmatched $endif"),
        ("{$if true}{$else}{$else}{$endif}", "after $ELSE"),
        ("{$if 18446744073709551616}{$endif}", "exceeds 64 bits"),
        ("{$if defined(X}{$endif}", "expected ')'"),
        ("{$ifopt q?}{$endif}", "expected +, -, ON or OFF"),
        ("const X = 'bad", "unterminated Pascal string"),
        ("|", "unexpected character '|'"),
        ("\x00", "unexpected control character #0"),
    ]:
        reject(compiler, work, f"program p;\n{fragment}\nbegin end.", message)


def test_scanner_bad_numbers(compiler, work):
    for literal, message in [
        ("$10000000000000000", "exceeds 64 bits"),
        ("18446744073709551616", "exceeds 64 bits"),
        ("$G", "invalid base-16 number"),
        ("%102", "invalid base-2 number"),
        ("&78", "invalid base-8 number"),
        ("2.5e-", "expected digit in real exponent"),
        ("1e999999", "real literal out of range"),
        ("#", "expected character code"),
        ("#$110000", "invalid character code"),
    ]:
        reject(compiler, work, f"program p; const X = {literal}; begin end.", message)
    reject(compiler, work, "program p; const X =\n'ok'#$110000; begin end.", "main.pas:2:5")


def test_scanner_bad_includes(compiler, work):
    reject(compiler, work, "program p; {$I ''} begin end.", "expected include filename")
    reject(compiler, work, "program p; {$I 'bad.inc} begin end.", "unterminated quoted path")
    reject(compiler, work, "program p; {$I 'ok.inc' extra} begin end.", "after quoted path")
    reject(compiler, work, "program p; {$I ok.inc\x00bad} begin end.", "NUL in compiler directive",
           files={"ok.inc": ""})
    reject(compiler, work, "program p; {$I missing.inc} begin end.", "cannot read include 'missing.inc'")
    reject(compiler, work, "program p; {$I loop.inc} begin end.", "include nesting exceeds",
           files={"loop.inc": "{$I loop.inc}"})
    reject(compiler, work, "program p; {$I broken.inc} begin end.", "broken.inc:2:1",
           files={"broken.inc": "// comment\n{$pop}"})
    reject(compiler, work, "program p; {$I outer.inc} begin end.", "inner.inc:2:3",
           files={"outer.inc": "{$I inner.inc}", "inner.inc": "// comment\r\n  (* open"})


def test_macro_directives(compiler, work):
    source = """
program MacroDirectives;
{$mode objfpc}{$macro on}
{$define Width :=
  {$ifopt r+} 13 {checked} {$else} 8 {$endif}
}
{$define Once := {$undef Once} 32 }
{$define Change := 5 {$define Change := 9} + 1}
begin
  {$R-} Write(Width, ' ');
  {$R+} Writeln(Width, ' ', Once, ' ', {$ifdef Once} 0 {$else} 1 {$endif});
  WriteLn(Change, ' ', Change)
end.
"""
    for mode in "objfpc", "delphi":
        check(compiler, work, source.replace("objfpc", mode), "8 13 32 1\n6 9\n")


def test_macros_and_multiline_strings(compiler, work):
    check(compiler, work, """program Lexical;
{$mode objfpc}{$H+}{$goto on}{$R+,Q-}
{$macro on}
{$define DOUBLED := (X*2)}
{$define N := 7}
{$region 'constants'}
const CtrlC = ^C; Two = ^M^J;
{$endregion}
type PInt = ^Integer;
label again;
var X: Integer; P: PInt; S: string;
begin
  X := N;
again:
  Writeln(DOUBLED, ' ', Ord(CtrlC), ' ', Length(Two));
  if X < 9 then begin Inc(X); goto again end;
  P := @X;
  Writeln(P^, ' ', Length('ab'^M'c'));
  {$if N > 5} Writeln('large') {$else} Writeln('small') {$endif};
  S := `one
  two ``x``
three`;
  Writeln(S);
  {$multilinestringtrimleft 6}
  S := `a
        b
      c`;
  Writeln(S);
  S := '''
    Hello
      there

    end
    ''';
  Writeln(S, '|');
  {$multilinestringlineending crlf}
  Writeln(Length(`a
b`))
end.
""", "14 3 2\n16 3 2\n18 3 2\n9 4\nlarge\none\n  two `x`\nthree\na\n  b\nc\n"
     "Hello\n  there\n\nend|\n4\n")
    reject(compiler, work, "program Loop; {$macro on}{$define A := A} var x: A; begin end.", "expands without end")
    reject(compiler, work, "program Text; begin Writeln(`abc) end.", "unterminated multiline string")
    reject(compiler, work, "program Indent; begin Writeln(\'\'\'\n a\n  \'\'\') end.", "indented less")
    reject(compiler, work, "program Unknown; {$nosuchthing} begin end.", "unsupported compiler directive")


def test_declaration_switches(compiler, work):
    check(compiler, work, """
{$mode objfpc}{$modeswitch ansistrings+}
{$modeswitch nestedcomments-}{$modeswitch duplicatelocals+}
{$modeswitch repeatforward-}{$modeswitch allowinline+}
{ A literal opening brace { inside a comment }
type TNumber = class
  X: Integer;
  procedure SetX(X: Integer);
end;
procedure TNumber.SetX(X: Integer);
begin Self.X := X end;
function Twice(N: Integer): Integer; forward;
function Twice;
begin Result := N * 2 end;
var A: TNumber; S: String;
begin
  A := TNumber.Create;
  A.SetX(Twice(21));
  WriteLn(A.X, ' ', SizeOf(S) = SizeOf(Pointer));
  A.Free
end.
""", "42 TRUE\n")
    reject(compiler, work, """
{$mode delphi}{$modeswitch repeatforward+}
function F(X: Integer): Integer; forward;
function F; begin Result := X end;
begin end.
""", "missing function result type")


def test_pointer_to_procvar(compiler, work):
    source = """
{$mode objfpc}{$modeswitch classicprocvars+}{$modeswitch pointertoprocvar+}
type TCallback = function(N: Integer): Integer;
function Twice(N: Integer): Integer;
begin Result := N * 2 end;
function Apply(F: TCallback): Integer; overload;
begin Result := F(5) end;
function Apply(N: Integer): Integer; overload;
begin Result := N end;
var Raw: Pointer; C: TCallback;
begin
  Raw := @Twice;
  C := Raw;
  WriteLn(C(16) + Apply(Raw))
end.
"""
    check(compiler, work, source, "42\n")
    reject(compiler, work, source.replace("pointertoprocvar+", "pointertoprocvar-"), "incompatible types")


def test_include_variables(compiler, work):
    from unittest.mock import patch

    source = """program Includes;
const Version = {$i %FPCVERSION%};
procedure Run;
const Name = {$i %CurrentRoutine%};
  procedure Nested;
  begin WriteLn({$include %currentroutine%}, ' ', Name) end;
begin Nested end;
begin
  WriteLn({$i %DATE%}, ' ', {$i %TIME%});
  WriteLn({$i %DateYear%} + 1, ' ', {$i %DateMonth%}, ' ', {$i %DateDay%}, ' ',
          {$i %TimeHour%}, ' ', {$i %TimeMinute%}, ' ', {$i %TimeSecond%});
  WriteLn({$i %currentroutine%}, ' ', Version);
  {$macro on}
  WriteLn(FPC_VERSION, '.', FPC_RELEASE, '.', FPC_PATCH, ' ', FPC_FULLVERSION);
  {$macro off}
  Run;
  {$i lib/place.inc}
end.
"""
    files = {"lib/place.inc": "WriteLn({$i %file%}, ':', {$i %line%})"}
    for epoch, stamp in (("0", "1970/01/01 00:00:00\n1971 1 1 0 0 0"),
                         ("12345678", "1970/05/23 21:21:18\n1971 5 23 21 21 18")):
        with patch.dict("os.environ", SOURCE_DATE_EPOCH=epoch):
            check(compiler, work, source, stamp + "\n$PASCALMAIN 3.3.1\n3.3.1 30301\nNested Run\nplace.inc:1\n",
                  flags=("--separate",), files=files)


def test_classic_procvars(compiler, work):
    source = """
{$mode objfpc}{$H+}
{$modeswitch classicprocvars+}{$modeswitch pointertoprocvar+}{$T+}
uses Generics.Defaults;
type
  TGet = function: Integer;
  TNumber = class
    function ReadValue: Integer;
  end;
  TMethod = function: Integer of object;
function Value: Integer;
begin Result := 21 end;
function TNumber.ReadValue: Integer;
begin Result := 7 end;
function Compare(const A, B: ShortString): SizeInt;
begin Result := Length(A) - Length(B) end;
var C: specialize IComparer<ShortString>; F: TGet; N: TNumber; M: TMethod;
begin
  C := specialize TComparer<ShortString>.Construct(@Compare);
  WriteLn(C.Compare('a', 'bbb'));
  F := Value;
  WriteLn(@F = @Value, ' ', F + F);
  N := TNumber.Create;
  M := N.ReadValue;
  WriteLn(M());
  N.Free
end.
"""
    check(compiler, work, source, "-2\nTRUE 42\n7\n")
    for option in ("classicprocvars", "pointertoprocvar"):
        reject(compiler, work, source.replace(option + "+", option + "-"), "incompatible signature")


def test_procvar_distance(compiler, work):
    check(compiler, work, """
program Callbacks;
{$mode objfpc}
type TStep = function(N: Integer): Integer; near;
var X: function(N: Integer): Integer; far;
    Y: TStep;
function Next(N: Integer): Integer; far;
begin Result := N + 1 end;
begin X := @Next; Y := X; WriteLn(Y(41)) end.
""", "42\n")


def test_explicit_callback_cast(compiler, work):
    source = """
{$mode objfpc}{$modeswitch pointertoprocvar-}
type TUpdate = procedure(P: PInteger);
procedure Update(var Value: Integer);
begin Inc(Value) end;
var X: Integer; Fn: TUpdate;
begin
  X := 41;
  Fn := TUpdate(@Update);
  Fn(@X);
  WriteLn(X)
end.
"""
    check(compiler, work, source, "42\n")
    reject(compiler, work, source.replace("TUpdate(@Update)", "@Update"), "incompatible signature")


def test_procvar_code_slot(compiler, work):
    source = """
program Callbacks;
{$mode delphi}
type
  TCallback = function(N: Integer): Integer;
  TBound = function(N: Integer): Integer of object;
  TCalc = class
    Base: Integer;
    function Add(N: Integer): Integer;
    function Sub(N: Integer): Integer;
  end;
function Twice(N: Integer): Integer;
begin Result := N * 2 end;
function TCalc.Add(N: Integer): Integer;
begin Result := Base + N end;
function TCalc.Sub(N: Integer): Integer;
begin Result := Base - N end;
var A, B: TCallback; F, G: TBound; X, Y: TCalc;
begin
  @A := @Twice;
  @B := @A;
  @A := nil;
  WriteLn(Assigned(A), ' ', B(21), ' ', @@A <> @@B);
  X := TCalc.Create;
  Y := TCalc.Create;
  X.Base := 100;
  Y.Base := 10;
  F := X.Add;
  G := Y.Sub;
  @F := @G;
  WriteLn(F(2), ' ', G(2));
  X.Free;
  Y.Free
end.
"""
    check(compiler, work, source, "FALSE 42 TRUE\n98 8\n")
    reject(compiler, work, source.replace("mode delphi", "mode objfpc"), "expected writable assignment target")
    reject(compiler, work, source.replace("@A := nil", "@@A := nil"), "expected writable assignment target")


def test_target_fpu(compiler, work):
    check(compiler, work, """
program TargetFpu;
begin
  {$if defined(CPUAARCH64) and defined(FPUVFP)}
    WriteLn('ok')
  {$elseif defined(CPUX86_64) and defined(FPUSSE64)}
    WriteLn('ok')
  {$endif}
end.
""", "ok\n")


def test_rtti_selection(compiler, work):
    source = """
program Selection;
{$mode objfpc}{$push}
{$RTTI EXPLICIT FIELDS(DefaultFieldRttiVisibility) PROPERTIES([vcPublic])}
uses TypInfo;
type TBox = class
  Value: Integer;
  property P: Integer read Value;
end;
{$pop}{$RTTI INHERIT}
begin WriteLn(GetPropInfo(TBox, 'P') = nil) end.
"""
    check(compiler, work, source, "TRUE\n")
    reject(compiler, work, source.replace("vcPublic", "notVisibility"), "expected a visibility class")
    reject(compiler, work, source.replace("INHERIT", "EXPLICIT"), "requires a member selection")
