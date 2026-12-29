"""Members of classes, records and objects beyond fields and methods."""
from pascal.support import check

BOTH = ((), ("--separate",))


def test_type_bodies(compiler, work):
    source = """
program Bodies;
{$mode objfpc}{$H+}
type
  TBase = object
    X: Integer;
    S: string;
    constructor Init(AX: Integer);
    procedure Show; virtual;
    procedure Go;
    destructor Done; virtual;
  end;
  PBase = ^TBase;
  TChild = object(TBase)
    Y: Integer;
    constructor Init(AX: Integer);
    procedure Show; virtual;
    destructor Done; virtual;
  end;
  PChild = ^TChild;
  TCounter = class
  private
    class var FCount: Integer; FName: string;
    class function GetTwice: Integer; static;
    class procedure SetCount(V: Integer); static;
  public
    const Limit = 10; Names: array[0..1] of string = ('one', 'two');
    var Field, Other: Integer;
    class constructor Create;
    class destructor Destroy;
    constructor Create;
    class property Count: Integer read FCount write SetCount;
    class property Twice: Integer read GetTwice;
    property Mine: Integer read FCount;
  end;
  TRec = record
    A: Byte;
    case Integer of
      0: (B: Integer; case Boolean of False: (C: Byte); True: (D, E: Word));
      1: (F: Int64);
  end;
  TPt = record
    X, Y: Integer;
    class var Made: Integer;
    constructor Create(AX, AY: Integer);
    class function Origin: TPt; static;
  end;
  TCounterHelper = class helper for TCounter
    procedure Hello;
    class procedure Shout;
    function Sum: Integer;
  end;
  TDeep = class(TCounter) end;
constructor TBase.Init(AX: Integer);
begin X := AX; S := 'b' end;
procedure TBase.Show; begin WriteLn('base ', X, S) end;
procedure TBase.Go; begin Show end;
destructor TBase.Done; begin WriteLn('done base') end;
constructor TChild.Init(AX: Integer);
begin inherited Init(AX + 1); Y := 5 end;
procedure TChild.Show; begin inherited Show; WriteLn('child ', Y) end;
destructor TChild.Done; begin WriteLn('done child'); inherited Done end;
class constructor TCounter.Create; begin FCount := 3; FName := 'n'; WriteLn('cc') end;
class destructor TCounter.Destroy; begin WriteLn('cd ', FCount) end;
constructor TCounter.Create; begin Inc(FCount); Field := Limit end;
class function TCounter.GetTwice: Integer; begin Result := FCount * 2 end;
class procedure TCounter.SetCount(V: Integer); begin FCount := V end;
constructor TPt.Create(AX, AY: Integer); begin X := AX; Y := AY; Inc(Made) end;
class function TPt.Origin: TPt; begin Result := TPt.Create(0, 7) end;
procedure TCounterHelper.Hello; begin WriteLn('hello ', Field, ' ', ClassName) end;
class procedure TCounterHelper.Shout; begin WriteLn('shout ', ClassName) end;
function TCounterHelper.Sum: Integer; begin Result := Field + FCount end;
var c: TChild; p: PBase; t: TCounter; r: TRec; q: TPt; d: TDeep;
begin
  c.Init(1); c.Go; p := @c; p^.Show;
  p := New(PChild, Init(20)); p^.Go; Dispose(p, Done);
  New(p, Init(7)); p^.Go; Dispose(p, Done);
  t := TCounter.Create;
  WriteLn(TCounter.Count, ' ', t.Mine, ' ', TCounter.Twice, ' ', TCounter.Limit, TCounter.Names[1]);
  TCounter.Count := 40; t.FCount := t.FCount + 1; WriteLn(TCounter.FCount);
  t.Hello; TCounter.Shout; WriteLn(t.Sum);
  d := TDeep.Create; d.Hello; TDeep.Shout; d.Free; t.Free;
  r.D := 513; WriteLn(r.C, ' ', SizeOf(TRec));
  q := TPt.Create(3, 4); WriteLn(q.X, q.Y, TPt.Origin.Y, TPt.Made);
  c.Done;
end.
"""
    expected = """\
cc
base 2b
child 5
base 2b
child 5
base 21b
child 5
done child
done base
base 7b
done base
4 4 8 10two
41
hello 10 TCounter
shout TCounter
51
hello 10 TDeep
shout TDeep
1 16
3472
done child
done base
cd 42
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_destructor_raises_after_failed_construction(compiler, work):
    source = """
program Replace;
{$mode objfpc}
uses SysUtils;
type
  TFragile = class
    constructor Create;
    destructor Destroy; override;
  end;
constructor TFragile.Create; begin raise Exception.Create('create') end;
destructor TFragile.Destroy; begin inherited; raise Exception.Create('destroy') end;
begin
  try
    TFragile.Create
  except
    on E: Exception do WriteLn(E.Message)
  end
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "destroy\n", flags=flags)
