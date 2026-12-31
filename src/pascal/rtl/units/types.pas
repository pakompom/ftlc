unit Types;
interface
type
  TListCallback = procedure(Data, Arg: Pointer) of object;
  TListStaticCallback = procedure(Data, Arg: Pointer);
  {$push}{$packenum 4}
  TDuplicates = (dupIgnore, dupAccept, dupError);
  {$pop}
  TPoint = record
    X, Y: Integer;
    constructor Create(AX,AY: Integer); inline;
    class operator Add(const A,B: TPoint): TPoint; inline;
    class operator Subtract(const A,B: TPoint): TPoint; inline;
    class operator Equal(const A,B: TPoint): Boolean; inline;
  end;
  PPoint = ^TPoint;
  TPointF = record
    X, Y: Single;
    class operator Equal(const A,B: TPointF): Boolean; inline;
    class operator Multiply(const A,B: TPointF): TPointF; inline;
    class operator Multiply(const A: TPointF; K: Single): TPointF; inline;
    class operator Multiply(K: Single; const A: TPointF): TPointF; inline;
    class operator ** (const A,B: TPointF): Single; inline;
  end;
  PPointF = ^TPointF;
  TSize = record
    cx, cy: Integer;
    property Width: Integer read cx write cx;
    property Height: Integer read cy write cy;
    class operator Equal(const A,B: TSize): Boolean; inline;
  end;
  PSize = ^TSize;
  TRect = record
    constructor Create(ALeft,ATop,ARight,ABottom: Integer); overload;
    constructor Create(P1,P2: TPoint; Normalize: Boolean = False); overload;
    function IsEmpty: Boolean;
    function IntersectsWith(const R: TRect): Boolean;
    function CenterPoint: TPoint;
    procedure NormalizeRect;
    procedure Intersect(const R: TRect); overload;
    class function Intersect(const A,B: TRect): TRect; overload; static;
    procedure Union(const R: TRect); overload;
    class function Union(const A,B: TRect): TRect; overload; static;
    procedure Inflate(DX,DY: Integer);
    procedure Offset(DX,DY: Integer);
    function GetWidth: Integer;
    function GetHeight: Integer;
    procedure SetWidth(V: Integer);
    procedure SetHeight(V: Integer);
    property Width: Integer read GetWidth write SetWidth;
    property Height: Integer read GetHeight write SetHeight;
    class operator Equal(const A,B: TRect): Boolean; inline;
    case Integer of
      0: (Left, Top, Right, Bottom: Integer);
      1: (TopLeft, BottomRight: TPoint);
  end;
  PRect = ^TRect;
  TRectF = record
    class operator Implicit(const R: TRect): TRectF; inline;
    procedure Offset(DX,DY: Single);
    function GetWidth: Single;
    function GetHeight: Single;
    procedure SetWidth(V: Single);
    procedure SetHeight(V: Single);
    property Width: Single read GetWidth write SetWidth;
    property Height: Single read GetHeight write SetHeight;
    case Integer of
      0: (Left, Top, Right, Bottom: Single);
      1: (TopLeft, BottomRight: TPointF);
  end;
  PRectF = ^TRectF;
  TIntegerDynArray = array of Integer;
  TSingleDynArray = array of Single;
  TDoubleDynArray = array of Double;
  TByteDynArray = array of Byte;
  TStringDynArray = array of string;
  TRTLStringDynArray = TStringDynArray;
  TObjectDynArray = array of TObject;
function Size(W,H: Integer): TSize;
function Point(X,Y: Integer): TPoint;
function PointF(X,Y: Single): TPointF;
function Rect(L,T,R,B: Integer): TRect;
function RectF(L,T,R,B: Single): TRectF;
function Bounds(X,Y,W,H: Integer): TRect;
function EqualRect(const A,B: TRect): Boolean;
function PtInRect(const R: TRect; const P: TPoint): Boolean;
function IsRectEmpty(const R: TRect): Boolean;
function IntersectRect(var R: TRect; const A,B: TRect): Boolean; overload;
function IntersectRect(var R: TRectF; const A,B: TRectF): Boolean; overload;
function IntersectRect(var R: TRectF; const A: TRect; const B: TRectF): Boolean; overload;
function IntersectRect(var R: TRectF; const A: TRectF; const B: TRect): Boolean; overload;
function IntersectRect(const A,B: TRect): Boolean; overload;
function UnionRect(var R: TRect; const A,B: TRect): Boolean;
function InflateRect(var R: TRect; DX,DY: Integer): Boolean;
function OffsetRect(var R: TRect; DX,DY: Integer): Boolean;
implementation
uses MathSupport;
class operator TPointF.Equal(const A,B: TPointF): Boolean;
begin Result := SameSingle(A.X,B.X) and SameSingle(A.Y,B.Y) end;
function Size(W,H: Integer): TSize;
begin Result.cx := W; Result.cy := H end;
class operator TRectF.Implicit(const R: TRect): TRectF;
begin Result := RectF(R.Left,R.Top,R.Right,R.Bottom) end;
constructor TPoint.Create(AX,AY: Integer);
begin X := AX; Y := AY end;
constructor TRect.Create(ALeft,ATop,ARight,ABottom: Integer);
begin Self := Rect(ALeft,ATop,ARight,ABottom) end;
constructor TRect.Create(P1,P2: TPoint; Normalize: Boolean);
begin
  TopLeft := P1;
  BottomRight := P2;
  if Normalize then NormalizeRect
end;
class operator TPoint.Add(const A,B: TPoint): TPoint;
begin Result := Point(A.X + B.X,A.Y + B.Y) end;
class operator TPoint.Subtract(const A,B: TPoint): TPoint;
begin Result := Point(A.X - B.X,A.Y - B.Y) end;
class operator TPointF.Multiply(const A,B: TPointF): TPointF;
begin Result := PointF(A.X * B.X,A.Y * B.Y) end;
class operator TPointF.Multiply(const A: TPointF; K: Single): TPointF;
begin Result := PointF(A.X * K,A.Y * K) end;
class operator TPointF.Multiply(K: Single; const A: TPointF): TPointF;
begin Result := A * K end;
class operator TPointF.** (const A,B: TPointF): Single;
begin Result := A.X * B.X + A.Y * B.Y end;
class operator TPoint.Equal(const A,B: TPoint): Boolean;
begin Result := (A.X = B.X) and (A.Y = B.Y) end;
class operator TSize.Equal(const A,B: TSize): Boolean;
begin Result := (A.cx = B.cx) and (A.cy = B.cy) end;
class operator TRect.Equal(const A,B: TRect): Boolean;
begin Result := (A.TopLeft = B.TopLeft) and (A.BottomRight = B.BottomRight) end;
function TRect.IsEmpty: Boolean;
begin Result := (Right<=Left) or (Bottom<=Top) end;
function TRect.IntersectsWith(const R: TRect): Boolean;
begin Result := IntersectRect(Self,R) end;
procedure TRectF.Offset(DX,DY: Single);
begin
  Left := Left + DX; Top := Top + DY;
  Right := Right + DX; Bottom := Bottom + DY
end;
procedure TRect.NormalizeRect;
var V: Integer;
begin
  if Left > Right then begin V := Left; Left := Right; Right := V end;
  if Top > Bottom then begin V := Top; Top := Bottom; Bottom := V end
end;
procedure TRect.Offset(DX,DY: Integer);
begin OffsetRect(Self,DX,DY) end;
procedure TRect.Inflate(DX,DY: Integer);
begin InflateRect(Self,DX,DY) end;
class function TRect.Union(const A,B: TRect): TRect;
begin UnionRect(Result,A,B) end;
procedure TRect.Union(const R: TRect);
begin UnionRect(Self,Self,R) end;
class function TRect.Intersect(const A,B: TRect): TRect;
begin IntersectRect(Result,A,B) end;
procedure TRect.Intersect(const R: TRect);
begin IntersectRect(Self,Self,R) end;
function TRect.CenterPoint: TPoint;
begin
  Result.X := Left + (Right-Left) div 2;
  Result.Y := Top + (Bottom-Top) div 2
end;
function Bounds(X,Y,W,H: Integer): TRect;
begin Result := Rect(X,Y,X+W,Y+H) end;
function TRectF.GetWidth: Single;
begin Result := Right - Left end;
function TRectF.GetHeight: Single;
begin Result := Bottom - Top end;
procedure TRectF.SetWidth(V: Single);
begin Right := Left + V end;
procedure TRectF.SetHeight(V: Single);
begin Bottom := Top + V end;
function TRect.GetWidth: Integer;
begin Result := Right - Left end;
function TRect.GetHeight: Integer;
begin Result := Bottom - Top end;
procedure TRect.SetWidth(V: Integer);
begin Right := Left + V end;
procedure TRect.SetHeight(V: Integer);
begin Bottom := Top + V end;
function Point(X,Y: Integer): TPoint;
begin Result.X := X; Result.Y := Y end;
function PointF(X,Y: Single): TPointF;
begin Result.X := X; Result.Y := Y end;
function Rect(L,T,R,B: Integer): TRect;
begin
  Result.Left := L; Result.Top := T;
  Result.Right := R; Result.Bottom := B
end;
function RectF(L,T,R,B: Single): TRectF;
begin
  Result.Left := L; Result.Top := T;
  Result.Right := R; Result.Bottom := B
end;
function EqualRect(const A,B: TRect): Boolean;
begin Result := A = B end;
function PtInRect(const R: TRect; const P: TPoint): Boolean;
begin
  Result := (P.X >= R.Left) and (P.X < R.Right) and
            (P.Y >= R.Top) and (P.Y < R.Bottom)
end;
function IsRectEmpty(const R: TRect): Boolean;
begin Result := (R.Left >= R.Right) or (R.Top >= R.Bottom) end;
function IntersectRect(var R: TRect; const A,B: TRect): Boolean;
var C: TRect;
begin
  C := A;
  if C.Left < B.Left then C.Left := B.Left;
  if C.Top < B.Top then C.Top := B.Top;
  if C.Right > B.Right then C.Right := B.Right;
  if C.Bottom > B.Bottom then C.Bottom := B.Bottom;
  Result := not IsRectEmpty(C);
  if Result then R := C else R := Rect(0,0,0,0)
end;
function IntersectRect(const A,B: TRect): Boolean;
begin
  Result := (A.Left < B.Right) and (A.Right > B.Left) and
            (A.Top < B.Bottom) and (A.Bottom > B.Top)
end;
function IntersectRect(var R: TRectF; const A,B: TRectF): Boolean;
var C: TRectF;
begin
  C := A;
  if C.Left < B.Left then C.Left := B.Left;
  if C.Top < B.Top then C.Top := B.Top;
  if C.Right > B.Right then C.Right := B.Right;
  if C.Bottom > B.Bottom then C.Bottom := B.Bottom;
  Result := (C.Left<C.Right) and (C.Top<C.Bottom);
  if Result then R := C else R := RectF(0,0,0,0)
end;
function IntersectRect(var R: TRectF; const A: TRect; const B: TRectF): Boolean;
begin Result := IntersectRect(R,RectF(A.Left,A.Top,A.Right,A.Bottom),B) end;
function IntersectRect(var R: TRectF; const A: TRectF; const B: TRect): Boolean;
begin Result := IntersectRect(R,A,RectF(B.Left,B.Top,B.Right,B.Bottom)) end;
function UnionRect(var R: TRect; const A,B: TRect): Boolean;
var C: TRect;
begin
  C := A;
  if IsRectEmpty(A) then C := B
  else if not IsRectEmpty(B) then begin
    if C.Left > B.Left then C.Left := B.Left;
    if C.Top > B.Top then C.Top := B.Top;
    if C.Right < B.Right then C.Right := B.Right;
    if C.Bottom < B.Bottom then C.Bottom := B.Bottom;
  end;
  Result := not IsRectEmpty(C);
  if Result then R := C else R := Rect(0,0,0,0)
end;
function InflateRect(var R: TRect; DX,DY: Integer): Boolean;
begin
  Dec(R.Left, DX); Dec(R.Top, DY); Inc(R.Right, DX); Inc(R.Bottom, DY);
  Result := True
end;
function OffsetRect(var R: TRect; DX,DY: Integer): Boolean;
begin
  Inc(R.Left, DX); Inc(R.Top, DY); Inc(R.Right, DX); Inc(R.Bottom, DY);
  Result := True
end;
end.
