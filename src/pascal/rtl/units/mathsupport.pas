unit MathSupport;
interface
const SingleTolerance = 1E-4; DoubleTolerance = 1E-12;
function SameSingle(A,B: Single; Epsilon: Single = 0): Boolean; inline;
function SameDouble(A,B: Double; Epsilon: Double = 0): Boolean; inline;
implementation
// Scale the default tolerance by the smaller magnitude, with a minimum scale of 1.
function DefaultTolerance(A,B,Relative: Double): Double;
var Smaller: Double;
begin
  if Abs(A) < Abs(B) then Smaller := Abs(A) else Smaller := Abs(B);
  if Smaller > 1 then Result := Smaller*Relative else Result := Relative
end;

function SameSingle(A,B,Epsilon: Single): Boolean;
begin
  if Epsilon = 0 then Epsilon := DefaultTolerance(A,B,SingleTolerance);
  Result := (A = B) or (Abs(A - B) <= Epsilon) // subtracting equal infinities yields NaN
end;

function SameDouble(A,B,Epsilon: Double): Boolean;
begin
  if Epsilon = 0 then Epsilon := DefaultTolerance(A,B,DoubleTolerance);
  Result := (A = B) or (Abs(A - B) <= Epsilon) // subtracting equal infinities yields NaN
end;
end.
