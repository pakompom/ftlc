"""Compiled resources and translatable strings across Pascal units."""

import json
import struct
import subprocess

from pascal.support import check, reject


def _resources(*entries):
    def descriptor(value):
        if isinstance(value, int):
            return struct.pack("<HH", 0xffff, value)
        return value.encode("utf-16le") + b"\0\0"

    def align(data):
        return data + bytes(-len(data) % 4)

    data = struct.pack("<IIHHHH", 0, 32, 0xffff, 0, 0xffff, 0) + bytes(16)
    for kind, name, language, contents in entries:
        header = align(descriptor(kind) + descriptor(name)) + struct.pack("<IHHII", 0, 0x30, language, 0, 0)
        data += struct.pack("<II", len(contents), len(header) + 8) + header + align(contents)
    return data


def test_resource_stream(compiler, work):
    (work / "main.res").write_bytes(_resources(
        (10, "Alpha", 1033, b"en"),
        (10, "ALPHA", 0, b"A\0\xff\xa0"),
        (10, 27, 0, b"V\0"),
        ("hello", "alpha", 0, b"Q"),
        (10, "beta", 0, b""),
        (10, "é🌙", 0, b'"\\'),
    ))
    check(compiler, work, """
program ReadResources;
{$mode objfpc}{$H+}
uses SysUtils, Classes;
{$R *.res}
procedure Print(S: TResourceStream);
begin
  try
    Write(S.Size,' ',S.Position);
    while S.Position < S.Size do Write(' ',S.ReadByte);
    WriteLn
  finally S.Free end
end;
const BinaryType = PtrUInt(RT_RCDATA);
var S: TResourceStream;
begin
  Print(TResourceStream.Create(HInstance,'alpha',MakeIntResource(BinaryType)));
  Print(TResourceStream.CreateFromID(0,27,MakeIntResource(10)));
  Print(TResourceStream.Create(0,'#027',RT_RCDATA));
  Print(TResourceStream.Create(0,'alpha','HELLO'));
  Print(TResourceStream.Create(0,'beta',RT_RCDATA));
  Print(TResourceStream.Create(HInstance(),'é🌙',PWideChar(10)));
  try Print(TResourceStream.Create(0,'missing',RT_RCDATA))
  except on E:EResNotFound do WriteLn(E.Message) end;
  try Print(TResourceStream.CreateFromID(0,99,RT_RCDATA))
  except on E:EResNotFound do WriteLn(E.Message) end;
  S := TResourceStream.Create(HInstance,'Alpha',RT_RCDATA);
  try
    S.Seek(-2, soEnd);
    WriteLn(S.ReadByte);
    S.Size := 2;
    WriteLn(S.Size);
    try S.WriteByte(3) except on E:EStreamError do WriteLn(E.Message) end
  finally S.Free end
end.
""", """4 0 65 0 255 160
2 0 86 0
2 0 86 0
1 0 81
0 0
2 0 34 92
Resource "missing" not found
Resource "99" not found
255
4
Writing to TResourceStream is not supported
""")


def test_resource_handles(compiler, work):
    (work / "main.res").write_bytes(_resources(
        (10, "Alpha", 0, b"alpha"),
        (10, 7, 0, b"seven"),
        ("custom", "blank", 0, b""),
    ))
    check(compiler, work, """
program ResourceHandles;
{$mode objfpc}{$H+}
{$R *.res}
var H: TFPResourceHandle; P: PAnsiChar; S: string;
begin
  S := 'Alpha';
  H := FindResource(HInstance, PChar(S), RT_RCDATA);
  if H = 0 then Halt(1);
  P := LockResource(LoadResource(HInstance, H));
  WriteLn(SizeOfResource(HInstance, H), ' ', P[2]);
  WriteLn(H = FindResource(HInstance, 'ALPHA', RT_RCDATA));
  H := FindResource(HInstance, MakeIntResource(7), RT_RCDATA);
  P := LockResource(LoadResource(HInstance, H));
  WriteLn(P[2], ' ', H = FindResource(HInstance, '#007', RT_RCDATA));
  H := FindResource(HInstance, 'blank', 'CUSTOM');
  WriteLn(H <> 0, ' ', SizeOfResource(HInstance, H));
  WriteLn(FindResource(HInstance, 'missing', RT_RCDATA), ' ', SizeOfResource(HInstance, 0))
end.
""", "5 p\nTRUE\nv TRUE\nTRUE 0\n0 0\n")


def test_resource_diagnostics(compiler, work):
    source = "program P; {$R sample.res} begin end."
    reject(compiler, work, source.replace("sample.res", "sample.rc"), "expected a compiled .res file")
    reject(compiler, work, source, "cannot read resource 'sample.res'")
    valid = _resources((10, 27, 0, b"abcd"))
    for data, message in (
        (b"rc", "expected Win32 .res header"),
        (valid[:36], "truncated record"),
        (valid[:36] + bytes([255]) * 4 + valid[40:], "invalid header size"),
        (valid[:44] + b"ab" + valid[46:], "truncated type or name"),
        (valid[:44] + b"\0\xd8" + valid[46:], "invalid UTF-16"),
        (valid[:-1], "truncated payload"),
        (valid + valid[32:], "duplicate resource"),
    ):
        (work / "sample.res").write_bytes(data)
        reject(compiler, work, source, message)


def test_resource_dependencies(compiler, work):
    (work / "main.pas").write_text("""
program Assets;
{$mode delphi}
uses Classes, AssetUnit;
{$R *.res}
procedure Show(ID: Integer);
var S: TResourceStream;
begin
  try
    S := TResourceStream.CreateFromID(HInstance,ID,RT_RCDATA);
    try WriteLn(S.ReadByte) finally S.Free end
  except on EResNotFound do WriteLn('missing') end
end;
begin Show(First); Show(2) end.
""")
    (work / "AssetUnit.pas").write_text("""
unit AssetUnit;
interface
function First: Integer;
implementation
{$RESOURCE 'data file.res'}
function First: Integer;
begin Result := 1 end;
end.
""")
    assets = work / "assets"
    assets.mkdir()
    data = assets / "Data File.RES"
    cmd = [compiler, "--separate", "--time=json", "-O3", "-j2", "-Fiassets", "main.pas", "-o", "app"]

    def build(compiled, output):
        result = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert not result.returncode, result
        stats = json.loads(result.stderr)
        assert (stats["compiled"], stats["inputs"]) == (compiled, 2), stats
        if not compiled:
            assert stats["pascal"] == 0, stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == output

    data.write_bytes(_resources((10, 1, 0, b"a")))
    build(2, "97\nmissing\n")
    build(0, "97\nmissing\n")
    data.write_bytes(_resources((10, 1, 0, b"b")))
    build(1, "98\nmissing\n")
    default = work / "main.res"
    default.write_bytes(_resources((10, 2, 0, b"z")))
    build(1, "98\n122\n")
    shadow = work / "data file.res"
    shadow.write_bytes(_resources((10, 1, 0, b"c")))
    build(1, "99\n122\n")
    data.write_bytes(b"shadowed")
    build(0, "99\n122\n")
    default.unlink()
    shadow.unlink()
    assert subprocess.check_output([work / "app"], cwd=work, text=True) == "99\n122\n"


def test_resource_strings(compiler, work):
    messages = """
unit Messages;
interface
resourcestring
  Greeting = 'first';
function ReadGreeting: AnsiString;
implementation
function ReadGreeting: AnsiString;
begin Result := Greeting end;
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Translate;
uses Messages;
resourcestring
  Caption = 'World';
function Change(Name, Value: AnsiString; ID: LongInt; Data: Pointer): AnsiString;
begin
  WriteLn(Name, ':', ID);
  if Data = nil then Result := Value + '!' else Result := Value + '?'
end;
begin
  WriteLn(ReadGreeting, ' ', Caption);
  SetResourceStrings(@Change,nil);
  WriteLn(LoadResString(@Greeting), ' ', Caption);
  SetUnitResourceStrings('MESSAGES',@Change,@Caption);
  WriteLn(ReadGreeting, ' ', Caption);
  ResetResourceTables;
  WriteLn(ReadGreeting, ' ', Caption)
end.
""", """first World
translate.caption:6187300
messages.greeting:7145892
first! World!
messages.greeting:7145892
first? World!
first World
""", files={"messages.pas": messages}, flags=flags)


def test_gettext_catalogs(compiler, work):
    def catalog(endian, entries, slots=()):
        keys = list(entries) if slots else sorted(entries)
        strings = [s.encode() for s in keys + [entries[key] for key in keys]]
        table = 28 + len(keys) * 8
        hashes = table + len(keys) * 8
        data = bytearray(struct.pack(endian + "7I", 0x950412DE, 0, len(keys), 28, table, len(slots), hashes))
        offset = hashes + 4*len(slots)
        for s in strings:
            data.extend(struct.pack(endian + "II", len(s), offset))
            offset += len(s) + 1
        for slot in slots:
            data.extend(struct.pack(endian + "I", slot))
        return data + b"\0".join(strings) + b"\0"

    (work / "fr.mo").write_bytes(catalog("<", {"": "metadata", "City": "ville", "Road": "route"}))
    (work / "fr_CA.mo").write_bytes(catalog(">", {"Road": "chaussée"}))
    # Both single-byte keys start in slot two and advance by one.
    (work / "hashed.mo").write_bytes(catalog(">", {"D": "first", "A": "second"}, [2, 0, 1]))
    invalid = catalog("<", {"City": "bad"})
    struct.pack_into("<I", invalid, 32, 0xfffffffe)
    (work / "broken.mo").write_bytes(invalid)
    check(compiler, work, """
program Localized;
uses GetText, Types, SysUtils;
resourcestring
  City = 'City';
  Road = 'Road';
  Empty = '';
var IDs: TStringDynArray; I: Integer;
procedure Report(const FileName, UnitName: AnsiString; E: Exception; out ReRaise: Boolean);
begin
  if not (E is EMOFileError) then Halt(1);
  WriteLn(FileName);
  ReRaise := False
end;
begin
  with TMOFile.Create('hashed.mo') do
  try
    WriteLn(Translate('D'), ' ', Translate('A',Hash('A')), Translate('G'))
  finally Free end;
  IDs := GetLanguageIDList('fr_CA:fr:de_DE.UTF-8@euro:de', '', 'de_DE', 'C');
  for I := 0 to High(IDs) do Write(IDs[I], ' ');
  WriteLn;
  TranslateResourceStrings('%s.mo', IDs);
  WriteLn(City, ' ', Road, Empty);
  if Length(GetLanguageIDList('fr', 'C.UTF-8', '', 'de')) <> 0 then Halt(2);
  OnTranslationError := @Report;
  SetLength(IDs,1);
  TranslateResourceStrings('broken.mo', IDs);
  WriteLn(City, ' ', Road)
end.
""", "first second\nfr_CA fr de_DE de \nville chaussée\nbroken.mo\nville chaussée\n")
