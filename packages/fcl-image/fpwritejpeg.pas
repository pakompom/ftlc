unit FPWriteJPEG;
{$mode delphi}
{$pointermath on}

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

{ Baseline sequential JPEG with one 8x8 block per component. }
type
  TBlock = array[0..7,0..7] of Double;
  TCode = record
    Bits: Word;
    Count: Byte;
  end;
  TEncoder = record
    Data: array of Byte;
    Used: NativeInt;
    Pending: Cardinal;
    BitCount: Integer;
    Codes: array[0..1,0..255] of TCode;
    Quant: array[0..1,0..63] of Byte;
    Basis: TBlock;
    Previous: array[0..2] of Integer;
    procedure Put(Value: Integer); inline;
    procedure PutWord(Value: Integer);
    procedure PutBits(Value, Count: Integer);
    procedure Symbol(Table, Id: Integer); inline;
    procedure Amplitude(Table, Zeros, Value: Integer);
    procedure Huffman(Table: Integer);
    procedure Header(W, H, Quality: Integer);
    procedure EncodeBlock(Component: Integer; const Samples: TBlock);
    procedure Encode(Pixels: PFPColor; W, H, Quality: Integer);
  end;

const
  Zigzag: array[0..63] of Byte = (
     0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,
    12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
    58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63);

procedure TEncoder.Put(Value: Integer);
begin
  if Used = Length(Data) then SetLength(Data, Used * 2);
  Data[Used] := Byte(Value);
  Inc(Used)
end;

procedure TEncoder.PutWord(Value: Integer);
begin
  Put(Value shr 8);
  Put(Value)
end;

procedure TEncoder.PutBits(Value, Count: Integer);
var B: Byte;
begin
  Pending := (Pending shl Count) or (Cardinal(Value) and ((1 shl Count) - 1));
  Inc(BitCount, Count);
  while BitCount >= 8 do begin
    Dec(BitCount, 8);
    B := Byte(Pending shr BitCount);
    Put(B);
    if B = $FF then Put(0)
  end
end;

procedure TEncoder.Symbol(Table, Id: Integer);
begin
  PutBits(Codes[Table,Id].Bits, Codes[Table,Id].Count)
end;

procedure TEncoder.Amplitude(Table, Zeros, Value: Integer);
var Magnitude, N: Integer;
begin
  Magnitude := Abs(Value);
  N := 0;
  while Magnitude <> 0 do begin
    Inc(N);
    Magnitude := Magnitude shr 1
  end;
  Symbol(Table, Zeros * 16 + N);
  if Value < 0 then Dec(Value);
  if N <> 0 then PutBits(Value, N)
end;

{ Assign canonical codes in the order written to the DHT segment.
  All three components use the luminance Huffman tables from Annex K. }
procedure TEncoder.Huffman(Table: Integer);
const
  Counts: array[0..1,1..16] of Byte = (
    (0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0),
    (0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125));
  AC: array[0..161] of Byte = (
    $01,$02,$03,$00,$04,$11,$05,$12,$21,$31,$41,$06,$13,$51,$61,$07,
    $22,$71,$14,$32,$81,$91,$A1,$08,$23,$42,$B1,$C1,$15,$52,$D1,$F0,
    $24,$33,$62,$72,$82,$09,$0A,$16,$17,$18,$19,$1A,$25,$26,$27,$28,
    $29,$2A,$34,$35,$36,$37,$38,$39,$3A,$43,$44,$45,$46,$47,$48,$49,
    $4A,$53,$54,$55,$56,$57,$58,$59,$5A,$63,$64,$65,$66,$67,$68,$69,
    $6A,$73,$74,$75,$76,$77,$78,$79,$7A,$83,$84,$85,$86,$87,$88,$89,
    $8A,$92,$93,$94,$95,$96,$97,$98,$99,$9A,$A2,$A3,$A4,$A5,$A6,$A7,
    $A8,$A9,$AA,$B2,$B3,$B4,$B5,$B6,$B7,$B8,$B9,$BA,$C2,$C3,$C4,$C5,
    $C6,$C7,$C8,$C9,$CA,$D2,$D3,$D4,$D5,$D6,$D7,$D8,$D9,$DA,$E1,$E2,
    $E3,$E4,$E5,$E6,$E7,$E8,$E9,$EA,$F1,$F2,$F3,$F4,$F5,$F6,$F7,$F8,
    $F9,$FA);
var Code, Index, N, J, Id: Integer;
begin
  Put(Table shl 4);
  for N := 1 to 16 do Put(Counts[Table,N]);
  Code := 0;
  Index := 0;
  for N := 1 to 16 do begin
    Code := Code shl 1;
    for J := 1 to Counts[Table,N] do begin
      if Table = 0 then Id := Index else Id := AC[Index];
      Put(Id);
      Codes[Table,Id].Bits := Code;
      Codes[Table,Id].Count := N;
      Inc(Index);
      Inc(Code)
    end
  end
end;

procedure TEncoder.Header(W, H, Quality: Integer);
const
  Base: array[0..1,0..63] of Byte = (
    (16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,
     14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,
     18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,
     49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99),
    (17,18,24,47,99,99,99,99,18,21,26,66,99,99,99,99,
     24,26,56,99,99,99,99,99,47,66,99,99,99,99,99,99,
     99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,
     99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99));
var Scale, T, I, Q: Integer;
begin
  if Quality < 1 then Quality := 1;
  if Quality > 100 then Quality := 100;
  if Quality < 50 then Scale := 5000 div Quality else Scale := 200 - 2 * Quality;
  PutWord($FFD8);
  PutWord($FFE0); PutWord(16);
  Put(Ord('J')); Put(Ord('F')); Put(Ord('I')); Put(Ord('F')); Put(0);
  PutWord($0101); Put(0); PutWord(1); PutWord(1); PutWord(0);

  PutWord($FFDB); PutWord(132);
  for T := 0 to 1 do begin
    Put(T);
    for I := 0 to 63 do begin
      Q := (Base[T,Zigzag[I]] * Scale + 50) div 100;
      if Q < 1 then Q := 1;
      if Q > 255 then Q := 255;
      Quant[T,I] := Q;
      Put(Q)
    end
  end;
  PutWord($FFC0); PutWord(17); Put(8); PutWord(H); PutWord(W); Put(3);
  for I := 1 to 3 do begin
    Put(I); Put($11); Put(Ord(I <> 1))
  end;
  PutWord($FFC4); PutWord(210);
  Huffman(0);
  Huffman(1);
  PutWord($FFDA); PutWord(12); Put(3);
  for I := 1 to 3 do begin
    Put(I); Put(0)
  end;
  Put(0); Put(63); Put(0)
end;

procedure TEncoder.EncodeBlock(Component: Integer; const Samples: TBlock);
var Rows: TBlock;
    Sum: Double;
    X, Y, U, V, I, Run, Q: Integer;
begin
  { Transform rows first, then quantize and emit coefficients in zigzag order. }
  for Y := 0 to 7 do
    for U := 0 to 7 do begin
      Sum := 0;
      for X := 0 to 7 do Sum := Sum + Samples[Y,X] * Basis[U,X];
      Rows[Y,U] := Sum
    end;
  Run := 0;
  for I := 0 to 63 do begin
    U := Zigzag[I] and 7;
    V := Zigzag[I] shr 3;
    Sum := 0;
    for Y := 0 to 7 do Sum := Sum + Rows[Y,U] * Basis[V,Y];
    Sum := Sum / Quant[Ord(Component <> 0),I];
    if Sum < 0 then Q := Trunc(Sum - 0.5) else Q := Trunc(Sum + 0.5);
    if I = 0 then begin
      Amplitude(0, 0, Q - Previous[Component]);
      Previous[Component] := Q
    end else if Q = 0 then Inc(Run)
    else begin
      while Run >= 16 do begin
        Symbol(1, $F0);
        Dec(Run, 16)
      end;
      Amplitude(1, Run, Q);
      Run := 0
    end
  end;
  if Run <> 0 then Symbol(1, 0)
end;

procedure TEncoder.Encode(Pixels: PFPColor; W, H, Quality: Integer);
var Samples: array[0..2] of TBlock;
    Row: PFPColor;
    X, Y, U, V, C, Top, Left, R, G, B: Integer;
begin
  SetLength(Data, 4096);
  Header(W, H, Quality);
  for U := 0 to 7 do
    for X := 0 to 7 do
      if U = 0 then Basis[U,X] := 0.35355339059327376
      else Basis[U,X] := 0.5 * Cos(0.19634954084936208 * U * (2 * X + 1));
  for Top := 0 to (H - 1) div 8 do
    for Left := 0 to (W - 1) div 8 do begin
      { Repeat the last row or column at partial block edges. }
      for V := 0 to 7 do begin
        Y := Top * 8 + V;
        if Y >= H then Y := H - 1;
        Row := Pixels + NativeInt(Y) * W;
        for U := 0 to 7 do begin
          X := Left * 8 + U;
          if X >= W then X := W - 1;
          R := Row[X].Red shr 8;
          G := Row[X].Green shr 8;
          B := Row[X].Blue shr 8;
          Samples[0,V,U] := 0.299*R + 0.587*G + 0.114*B - 128;
          Samples[1,V,U] := -0.168736*R - 0.331264*G + 0.5*B;
          Samples[2,V,U] := 0.5*R - 0.418688*G - 0.081312*B
        end
      end;
      for C := 0 to 2 do EncodeBlock(C, Samples[C])
    end;
  if BitCount > 0 then PutBits($FF, 8 - BitCount);
  PutWord($FFD9)
end;

constructor TFPWriterJPEG.Create;
begin
  inherited Create;
  FQuality := 75
end;

procedure TFPWriterJPEG.WriteImage(Stream: TStream; Pixels: Pointer; W,H: Integer);
var Encoder: TEncoder;
begin
  if (Pixels = nil) or (W < 1) or (H < 1) or (W > 65535) or (H > 65535) then
    raise FPImageException.Create('Invalid JPEG dimensions');
  Encoder := Default(TEncoder);
  Encoder.Encode(Pixels, W, H, FQuality);
  if Encoder.Used > High(Integer) then raise FPImageException.Create('JPEG too large');
  Stream.WriteBuffer(Encoder.Data[0], Encoder.Used)
end;
end.
