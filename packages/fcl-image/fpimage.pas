unit FPImage;
{$mode delphi}

interface
uses Classes, SysUtils;
type
  FPImageException = class(Exception) end;
  TFPColor = record Red, Green, Blue, Alpha: Word end;
  PFPColor = ^TFPColor;
  TFPCustomImageWriter = class(TObject)
    procedure WriteImage(Stream: TStream; Pixels: Pointer; W,H: Integer); virtual; abstract;
  end;
  TFPMemoryImage = class(TObject)
  private
    FWidth, FHeight: Integer;
    FData: array of TFPColor;
    function PixelIndex(X,Y: Integer): NativeInt;
    function GetColor(X,Y: Integer): TFPColor;
    procedure SetColor(X,Y: Integer; const Value: TFPColor);
  public
    constructor Create(AWidth,AHeight: Integer);
    procedure SaveToStream(Stream: TStream; Writer: TFPCustomImageWriter);
    property Width: Integer read FWidth;
    property Height: Integer read FHeight;
    property Colors[X,Y: Integer]: TFPColor read GetColor write SetColor;
  end;
implementation
constructor TFPMemoryImage.Create(AWidth,AHeight: Integer);
begin
  inherited Create;
  if (AWidth < 0) or (AHeight < 0) then raise FPImageException.Create('Invalid image dimensions');
  FWidth := AWidth;
  FHeight := AHeight;
  SetLength(FData, NativeInt(AWidth) * AHeight)
end;
function TFPMemoryImage.PixelIndex(X,Y: Integer): NativeInt;
begin
  if (X < 0) or (X >= FWidth) or (Y < 0) or (Y >= FHeight) then
    raise FPImageException.Create('Pixel outside image');
  Result := NativeInt(Y) * FWidth + X
end;
function TFPMemoryImage.GetColor(X,Y: Integer): TFPColor;
begin Result := FData[PixelIndex(X,Y)] end;
procedure TFPMemoryImage.SetColor(X,Y: Integer; const Value: TFPColor);
begin FData[PixelIndex(X,Y)] := Value end;
procedure TFPMemoryImage.SaveToStream(Stream: TStream; Writer: TFPCustomImageWriter);
begin
  if (Writer = nil) or (Stream = nil) or (Length(FData) = 0) then
    raise FPImageException.Create('Invalid image or output stream');
  Writer.WriteImage(Stream, @FData[0], FWidth, FHeight)
end;
end.
