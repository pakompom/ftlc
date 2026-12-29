"""Typed generic lists retain Pascal element ownership and FGL lookup behavior."""

from pascal.support import check


def test_fgl_list(compiler, work):
    source = """
program GenericLists;
{$mode objfpc}{$H+}{$modeswitch advancedrecords}
uses FGL, SysUtils;
var Released: Integer;
type
  TInts = specialize TFPGList<Integer>;
  TTexts = specialize TFPGList<String>;
  TEntry = class
    Value: Integer;
    destructor Destroy; override;
  end;
  TEntries = specialize TFPGList<TEntry>;
  TNumber = record
    Key: Integer;
    Text: String;
    class operator <>(const A, B: TNumber): Boolean;
  end;
  TNumbers = specialize TFPGList<TNumber>;
destructor TEntry.Destroy;
begin Inc(Released); inherited Destroy end;
class operator TNumber.<>(const A, B: TNumber): Boolean;
begin Result := A.Key <> B.Key end;
var L: TInts; S: TTexts; O: TEntries; R: TNumbers;
    I, Sum, Errors, V: Integer; Text: String; A, B: TEntry; N, M: TNumber;
begin
  L := TInts.Create;
  Writeln(L.First, ' ', L.Last, ' ', L.Count, ' ', L.Capacity);
  Writeln(L.Add(10), ' ', L.Add(30)); L.Insert(1,20); L.Insert(3,40);
  L.First := 11; L.Last := 41; L[1] := 21;
  Sum := 0; for I in L do Inc(Sum,I);
  Writeln(Sum, ' ', L.IndexOf(30), ' ', L.Remove(999), ' ', L.Extract(30), ' ', L.Count);
  Writeln(L.Remove(21), ' ', L.Extract(999), ' ', L.First, ' ', L.Last);
  L.Count := 1; L.Count := 3; Writeln(L[0], ' ', L[1], ' ', L[2]);
  L.Capacity := 12; Writeln(L.Capacity); L.Clear; Writeln(L.Count, ' ', L.Capacity);
  for I := 1 to 21 do L.Add(I); Writeln(L.Capacity);
  L.Capacity := 512; L.Count := 2; L.Delete(1); Writeln(L.Capacity);
  Errors := 0;
  try V := L[-1] except on E: FGL.EListError do Inc(Errors) end;
  try L[1] := 1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Delete(1) except on E: FGL.EListError do Inc(Errors) end;
  try L.Insert(2,1) except on E: FGL.EListError do Inc(Errors) end;
  try L.Count := -1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Capacity := 0 except on E: FGL.EListError do Inc(Errors) end;
  L.Clear;
  try L.First := 1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Last := 1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Count := MaxInt except on E: FGL.EListError do Inc(Errors) end;
  try L.Capacity := MaxInt except on E: FGL.EListError do Inc(Errors) end;
  Writeln(Errors);
  L.Capacity := 2; L.Add(1); L.Add(2); Sum := 0;
  for I in L do begin Inc(Sum,I); if I = 1 then L.Add(3) end;
  Writeln(Sum, ' ', L.Count); L.Free;
  S := TTexts.Create; S.Add('one'); S.Add('three'); S.Insert(1,'two');
  S.Add(S[0]); Text := S[1]; Text := S.Extract(Text); S.Delete(0);
  Writeln(Text, ' ', S.First, ' ', S.Last);
  S.Count := 1; S.Count := 3;
  Writeln(Length(S[1]), ' ', Length(S[2]), ' ', S.IndexOf('missing'));
  for Text in S do Write('[',Text,']'); Writeln; S.Free;
  O := TEntries.Create; A := TEntry.Create; B := TEntry.Create; A.Value := 42;
  O.Add(A); O.Insert(0,B); Writeln(O.IndexOf(A), ' ', O.Extract(A).Value);
  O.Clear; O.Free; Writeln(Released); A.Free; B.Free; Writeln(Released);
  R := TNumbers.Create; N.Key := 7; N.Text := 'managed'; R.Add(N);
  M.Key := 7; M.Text := 'other'; Writeln(R.IndexOf(M)); M := R.Extract(M); Writeln(Length(M.Text));
  M := R[0]; M := R.Extract(M); Writeln(M.Text);
  R.Add(N); R.Count := 0; R.Count := 1; M := R[0]; Writeln(M.Key, ' ', Length(M.Text));
  for N in R do Writeln(N.Key); R.Free
end.
"""
    expected = "0 0 0 0\n0 1\n103 2 -1 30 3\n1 0 11 41\n11 0 0\n12\n0 0\n28\n256\n10\n6 3\ntwo three one\n0 0 -1\n[three][][]\n1 42\n0\n2\n0\n0\nmanaged\n0 0\n0\n"
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, flags=flags)


def test_fgl_list_across_units(compiler, work):
    source = """
program SharedList;
{$mode objfpc}{$H+}
uses FGL, ListValues;
var Values: specialize TFPGList<String>; Value: String;
begin
  Values := specialize TFPGList<String>.Create;
  Fill(Values);
  Value := Values[0];
  Writeln(Values.Extract(Value), ' ', Values.Count);
  Values.Free
end.
"""
    files = {"listvalues.pas": """
unit ListValues;
{$mode objfpc}{$H+}
interface
uses FGL;
type TValues = specialize TFPGList<String>;
procedure Fill(Values: TValues);
implementation
procedure Fill(Values: TValues);
begin Values.Add('shared') end;
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "shared 0\n", files=files, flags=flags)
