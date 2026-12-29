unit FPWriteJPEG;
interface
uses Classes, FPImage;
type
  TFPWriterJPEG = class(TFPCustomImageWriter)
  private
    FQuality: Integer;
  public
    constructor Create;
    procedure WriteImage(Stream: TStream; Pixels: Pointer; W,H: Integer); override;
    property CompressionQuality: Integer read FQuality write FQuality;
  end;
implementation
function EncodeJPEG(Pixels: Pointer; W,H,Quality: Integer): RawByteString; external name 'ps_encode_jpeg';
constructor TFPWriterJPEG.Create;
begin inherited Create; FQuality := 75 end;
procedure TFPWriterJPEG.WriteImage(Stream: TStream; Pixels: Pointer; W,H: Integer);
var Data: RawByteString;
begin
  Data := EncodeJPEG(Pixels, W, H, FQuality);
  if (Length(Data) = 0) or (Length(Data) > High(Integer)) then
    raise FPImageException.Create('JPEG encoding failed');
  Stream.WriteBuffer(Data[1], Length(Data))
end;
end.
