from pascal.support import check, reject


def test_control_names(compiler, work):
    check(compiler, work, """
program Shadow;
var Continue: Boolean;
procedure Break;
begin Write('b') end;
procedure Exit;
begin Write('e') end;
begin
  Continue := True;
  if Continue then Break;
  Exit;
  System.Exit;
  Write('unreachable')
end.
""", "be")


def test_extreme_loop_bounds(compiler, work):
    check(compiler, work, """
program ExtremeLoops;
{$mode delphi}
{$Q+}{$R+}
uses SysUtils;
var
  i: Int64;
  u: QWord;
  b: Byte;
  total, calls: Integer;
function Limit: Int64;
begin
  Inc(calls);
  Result := Low(Int64)
end;
begin
  for i := High(Int64) - 2 to High(Int64) do begin
    Inc(total);
    if total > 3 then Halt(1);
    Continue
  end;
  for i := Low(Int64) + 2 downto Limit do
    try
      Continue
    finally
      Inc(total);
      if total > 6 then Halt(2)
    end;
  for u := High(QWord) - 2 to High(QWord) do begin
    Inc(total);
    if total > 9 then Halt(3)
  end;
  for u := 1 downto 0 do begin
    Inc(total);
    if total > 11 then Halt(4)
  end;
  for u := High(QWord) to 1 do Halt(8);
  for u := 1 downto High(QWord) do Halt(9);
  for b := 0 to 255 do begin
    if b = 13 then Break;
    Inc(total);
    if total > 24 then Halt(5)
  end;
  if b <> 13 then Halt(6);
  try
    for i := -2 to 2 do begin
      if i = 1 then raise Exception.Create('done');
      Inc(total);
      if total > 27 then Halt(7)
    end
  except
    on Exception do Inc(calls)
  end;
  Writeln(total, ' ', calls)
end.
""", "27 2\n")


def test_loop_bounds_and_cases(compiler, work):
    check(compiler, work, """
program Loops;
var B: Byte; I, Calls, Total: Integer;
function Limit: Byte;
begin
  Inc(Calls);
  Result := 255
end;
begin
  for B := 250 to Limit do
    case B of
      250, 252..253: Inc(Total, 2);
      251, 255: Continue;
    else
      Inc(Total, 10);
      Inc(Total)
    end;
  for B := 2 downto 0 do Inc(Total, B);
  I := 0;
  repeat
    Inc(I);
    if I = 2 then Continue;
    Inc(Total, I)
  until I = 3;
  while I > 0 do
    case I of
      2: Break;
    else
      Dec(I)
    end;
  writeln(Calls, ' ', Total, ' ', I)
end.
""", "1 24 2\n")


def test_implicit_predicate(compiler, work):
    check(compiler, work, """
program Callback;
type TPredicate = function: Boolean;
var Test: TPredicate; Count: Integer;
function More: Boolean;
begin
  Inc(Count);
  Result := Count < 3
end;
begin
  Test := @More;
  while Test do Write(Count);
  WriteLn(Count)
end.
""", "123\n")
    reject(compiler, work, "program Bad; begin if 1 then Write(7) end.", "Boolean condition")


def test_with_alias_and_goto(compiler, work):
    check(compiler, work, """
program Records;
label Done;
type TCell = record X, Y: Integer end;
var A: array[0..1] of TCell; N, X: Integer;
function Index: Integer;
begin
  Result := N;
  Inc(N)
end;
begin
  X := 17;
  with A[Index] do
  begin
    X := 42;
    Y := X + 1
  end;
  with A[0], A[1] do X := 12;
  if N = 1 then goto Done;
  Halt(1);
Done:
  writeln(X, ' ', A[0].Y, ' ', A[1].X)
end.
""", "17 43 12\n")


def test_for_in(compiler, work):
    check(compiler, work, """
program Elements;
type TIndex = (First, Second, Third);
const Numbers: array[4..6] of Integer = (3, 1, 4);
var S: set of 8..39; I: Integer; B: Byte; Ch: Char; Text: string; Index: TIndex;
begin
  for I in Numbers do Write(I);
  S := [10, 8..9, 38];
  for B in S do Write(' ', B);
  for I in [2, 4, 8] do Write(I);
  Text := 'abc';
  for Ch in Text do Write(Ch);
  for Ch in [] do Halt(1);
  for Text in ['one', 'two'] do Write(Text);
  for Index in TIndex do Write(Ord(Index));
  WriteLn
end.
""", "314 8 9 10 38248abconetwo012\n")


def test_enum_iteration_bounds(compiler, work):
    check(compiler, work, """
program Ordered;
type TStep = (Start = 5, Middle, Finish);
var I: TStep;
begin
  for I in TStep do WriteLn(Ord(I))
end.
""", "5\n6\n7\n")
    reject(compiler, work, """
program Sparse;
type TStep = (Start = 5, Finish = 8);
var I: TStep;
begin
  for I in TStep do WriteLn(Ord(I))
end.
""", "cannot enumerate an enumeration with gaps")


def test_cleanup_flow(compiler, work):
    check(compiler, work, """
program Cleanup;
function Test: Integer;
var I: Integer;
begin
  Result := 0;
  try
    for I := 1 to 8 do
      try
        if I = 2 then Continue;
        if I = 4 then Break;
        Inc(Result, I)
      finally
        Inc(Result, 10)
      end;
    try
      Exit(Result + 1)
    finally
      Inc(Result)
    end
  finally
    Inc(Result, 100)
  end
end;
begin writeln(Test) end.
""", "146\n")


def test_exception_acquisition(compiler, work):
    check(compiler, work, """
program HoldException;
{$mode objfpc}{$H+}
uses SysUtils;
type TProblem = class(Exception)
  destructor Destroy; override;
end;
var Released: Integer;
    Saved: Pointer;
destructor TProblem.Destroy;
begin Inc(Released); inherited Destroy end;
procedure RaiseAtCaller;
begin raise TProblem.Create('caller') at Get_Caller_Addr(Get_Frame) end;
begin
  try
    raise TProblem.Create('first') at Pointer(123)
  except
    Saved := AcquireExceptionObject;
    if AcquireExceptionObject <> Saved then Halt(1);
    ReleaseExceptionObject;
    WriteLn(Saved = Pointer(ExceptObject),' ',PtrUInt(ExceptAddr))
  end;
  WriteLn(Released,' ',TProblem(Saved).Message);
  TProblem(Saved).Free;
  try RaiseAtCaller except
    if AcquireExceptionObject <> Pointer(ExceptObject) then Halt(2);
    ReleaseExceptionObject;
    WriteLn(ExceptAddr <> nil)
  end;
  WriteLn(Released)
end.
""", "TRUE 123\n0 first\nTRUE\n2\n")


def test_exception_handlers(compiler, work):
    check(compiler, work, """
program Handlers;
uses SysUtils;
type EProblem = class(Exception)
  destructor Destroy; override;
end;
var Count: Integer;
destructor EProblem.Destroy;
begin
  Inc(Count);
  inherited Destroy
end;
begin
  try
    try
      try
        raise EProblem.Create('message')
      finally
        Write('a')
      end
    except
      on EConvertError do Halt(1);
      on E: EProblem do
      begin
        Write(E.Message);
        raise
      end
    end
  except
    on E: SysUtils.Exception do
      if E is EProblem then Write('b')
  end;
  writeln(Count)
end.
""", "amessageb1\n")


def test_invalid_jumps(compiler, work):
    reject(compiler, work, "program Oops; begin Break end.", "require a loop")
    reject(compiler, work, "program Oops; begin try writeln(7) finally Exit end end.",
           "cannot jump out of a finally block")
    reject(compiler, work, """
program Oops;
label Done;
begin
  try
    goto Done
  finally
    writeln(7)
  end;
Done:
end.
""", "main.pas:6:10: error: goto crosses an exception block boundary")


def test_owned_enumerator(compiler, work):
    source = """
program Enumerate;
type
  TCursor = class
    N: Integer;
    function MoveNext: Boolean;
    property Current: Integer read N;
    destructor Destroy; override;
  end;
  TSequence = class
    Empty: Boolean;
    function GetEnumerator: TCursor;
  end;
var Destroyed: Integer;
function TCursor.MoveNext: Boolean;
begin
  Inc(N);
  Result := N <= 5
end;
destructor TCursor.Destroy;
begin
  Inc(Destroyed);
  inherited Destroy
end;
function TSequence.GetEnumerator: TCursor;
begin
  if Empty then Exit(nil);
  Result := TCursor.Create
end;
function FirstPair(Values: TSequence): Integer;
var N: Integer;
begin
  Result := 0;
  for N in Values do
  begin
    Inc(Result, N);
    if N = 2 then Exit
  end
end;
var Values: TSequence;
begin
  Values := TSequence.Create;
  WriteLn(FirstPair(Values));
  Values.Empty := True;
  WriteLn(FirstPair(Values));
  WriteLn(Destroyed);
  Values.Free
end.
"""
    check(compiler, work, source, "3\n0\n1\n")
    helper = source.replace("Empty: Boolean;", "Empty: Boolean; end; TExt = class helper for TSequence")
    check(compiler, work, helper.replace("TSequence.GetEnumerator", "TExt.GetEnumerator"), "3\n0\n1\n")


def test_case_labels(compiler, work):
    check(compiler, work, """
program Cases;
{$mode objfpc}
var A: string[12]; B: Char;
begin
  A := 'xy';
  B := #128;
  case A of
    'xy': Write(3);
    'z': Write(4)
  end;
  case B of
    #126..#130: WriteLn(5)
  end
end.
""", "35\n")
    reject(compiler, work, """
program Overlap;
var I: Integer;
begin
  case I of
    -5..-1, 3: Write(1);
    -2..2: Write(2)
  end
end.
""", "duplicate case label")


def test_pending_exception(compiler, work):
    check(compiler, work, """
program Pending;
uses SysUtils;
begin
  try
    try
      raise Exception.Create('first')
    finally
      Write(Exception(ExceptObject).Message);
      try
        raise EConvertError.Create('second')
      except
        on E: EConvertError do Write(E.Message)
      end;
      Write(Exception(ExceptObject).Message);
      raise Exception.Create('last')
    end
  except
    on E: Exception do WriteLn(E.Message)
  end
end.
""", "firstsecondfirstlast\n")


def test_statement_diagnostics(compiler, work):
    for statement, column, message in (
        ("while 1 do Break", 9, "expected a Boolean condition"),
        ("repeat until Boolean", 16, "expected a Boolean condition"),
        ("case I of True: Write(1) end", 13, "incompatible case label type"),
        ("case I of 9..3: Write(1) end", 13, "invalid case range"),
        ("case I of I: Write(1) end", 13, "expected constant case label"),
        ("case I of end", 13, "expected case label"),
        ("for I := 0 to False do Write(I)", 17, "loop bound is incompatible"),
        ("for B := 1 to 256 do Write(B)", 17, "constant loop bound is outside"),
        ("for I := 1 to 2 do I := 4", 22, "cannot modify a read-only value"),
        ("for A[1] := 1 to 2 do Write(I)", 7, "for loop requires a simple"),
        ("for I in [1, 2] do I := 0", 22, "cannot modify a read-only value"),
        ("I := Write(7)", 8, "a procedure does not return a value"),
        ("I", 3, "expected assignment or procedure call"),
        ("(I + F())", 3, "expected assignment or procedure call"),
        ("F() := 3", 3, "expected writable assignment target"),
        ("'abc'[1] := 'a'", 3, "expected writable assignment target"),
        ("Continue", 3, "Break and Continue require a loop"),
        ("Exit(7)", 3, "Exit with a value requires a function"),
        ("raise TObject", 9, "raise requires an exception object"),
        ("raise", 3, "bare raise requires an exception handler"),
    ):
        reject(compiler, work, f"""program Bad;
var I: Integer; B: Byte; A: array[1..2] of Integer;
function F: Integer; begin Result := 1 end;
begin
  {statement}
end.
""", f"main.pas:5:{column}: error: {message}")


def test_const_parameter_targets(compiler, work):
    for target, column in (("R.X", 5), ("A[1]", 3), ("S[1]", 3), ("with R do X", 13)):
        reject(compiler, work, f"""program Bad;
type TRec = record X: Integer end;
procedure P(const R: TRec; const A: array of Integer; const S: string);
begin
  {target} := 0
end;
begin end.
""", f"main.pas:5:{column}: error: cannot modify a read-only value")
    check(compiler, work, """
program Indirect;
type TIntArray = array of Integer;
procedure Fill(const P: PInteger; const V: TIntArray);
begin
  P^ := 7;
  V[0] := P^ + 1
end;
var N: Integer; Values: TIntArray;
begin
  SetLength(Values, 1);
  Fill(@N, Values);
  WriteLn(N, ' ', Values[0])
end.
""", "7 8\n")


def test_property_read_statement(compiler, work):
    check(compiler, work, """
program Getter;
type TCounter = class
  N: Integer;
  function Next: Integer;
  property Value: Integer read Next;
end;
function TCounter.Next: Integer;
begin
  Inc(N);
  Result := N
end;
var Counter: TCounter;
begin
  Counter := TCounter.Create;
  Counter.Value;
  WriteLn(Counter.Value);
  Counter.Free
end.
""", "2\n")


def test_set_and_array_constructors(compiler, work):
    check(compiler, work, """
program Lists;
var C, Last: Char;
procedure Visit(const A: array of Integer);
begin
  Write(A[0], A[1], ' ')
end;
begin
  Visit([2, 2]);
  Last := #255;
  for C in [#128..#129, Last] do Write(Ord(C), ' ');
  WriteLn(Ord(Last in [#255]))
end.
""", "22 128 129 255 1\n")
    for statement, column in (
        ("S := [1..4, 3]", 15),
        ("for I in [1, 1] do Write(I)", 16),
        ("if I in [1, 1] then Write(I)", 15),
    ):
        reject(compiler, work, f"""program Bad;
var I: Integer; S: set of Byte;
begin
  {statement}
end.
""", f"main.pas:4:{column}: error: duplicate set element")


def test_raise_address(compiler, work):
    check(compiler, work, """
program CallSite;
uses SysUtils;
var Site: CodePointer;
function Failure: Exception;
begin Write('exception '); Result := Exception.Create('caller') end;
function Location: Pointer;
begin Write('address '); Result := Site end;
function Caller: Pointer;
begin Write('frame '); Result := Get_Caller_Frame(Get_Frame) end;
begin
  if (CaptureBacktrace(0,1,@Site) <> 1) or (Site = nil) then Halt(1);
  try
    try
      raise Failure at Location, Caller
    except
      if ExceptAddr <> Site then Halt(2);
      raise
    end
  except
    on E: Exception do WriteLn(E.Message,' ',ExceptAddr = Site)
  end
end.
""", "frame address exception caller TRUE\n")
