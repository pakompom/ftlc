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
        ("FPC_MAJOR = 3", "unsupported $IF condition"),
        ("FPC_PATCH = 1", "has no numeric value"),
    ]:
        reject(compiler, work, f"""program Invalid;
{{$undef FPC_PATCH}}{{$define FPC_PATCH}}
{{$if {expr}}}{{$endif}}
begin end.
""", message)
    reject(compiler, work, "program Invalid;\n(*$if\n  FPC_VERSION > Wrong*)\nbegin end.",
           "main.pas:3:17: error: unsupported $IF condition")
