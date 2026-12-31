"""Program arguments, child status and redirected streams."""

from pascal.support import check

BOTH = ((), ("--separate",))


def test_execute_process(compiler, work):
    source = """
program ExecuteChild;
{$mode objfpc}{$H+}
uses SysUtils;
begin
  if ParamCount > 0 then begin
    if (ParamCount = 3) and (ParamStr(1) = 'a b') and (ParamStr(2) = '') and
       (ParamStr(3) = '$HOME') then Halt(7);
    Halt(19)
  end;
  WriteLn(ExecuteProcess(ParamStr(0), '"a b" "" $HOME'));
  WriteLn(ExecuteProcess(ParamStr(0), ['a b', '', '$HOME']));
  try ExecuteProcess('./missing', [])
  except on E: EOSError do WriteLn(E.ErrorCode) end
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "7\n7\n127\n", flags=flags)
