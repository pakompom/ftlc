from pascal.support import check


def test_crt_colors(compiler, work):
    # Redirected output contains the text without terminal control codes.
    check(compiler, work, """
program Palette;
uses Crt;
begin
  Write(TextAttr, ' ');
  TextColor(White);
  TextBackground(Red);
  Write(TextAttr, ' ');
  TextBackground(Blue + 8);
  TextColor(White + Blink);
  Write(TextAttr, ' ');
  LowVideo;
  Write(TextAttr, ' ');
  HighVideo;
  Write(TextAttr, ' ');
  TextColor(Yellow);
  Write(TextAttr, ' ');
  NormVideo;
  WriteLn(TextAttr)
end.
""", "7 79 159 151 159 30 7\n")
