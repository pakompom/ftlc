unit Generics.Defaults;
interface
type
  TComparison<T> = reference to function(const Left, Right: T): Integer;
  TEqualityComparison<T> = reference to function(const Left, Right: T): Boolean;
  THasher<T> = reference to function(const Value: T): Integer;
  IComparer<T> = interface
    function Compare(const Left, Right: T): Integer;
  end;
  IEqualityComparer<T> = interface
    function Equals(const Left, Right: T): Boolean;
    function GetHashCode(const Value: T): Integer;
  end;
  // The default compares strings by content, numbers by value, references
  // by identity and records by their bytes.
  TComparer<T> = class(TInterfacedObject, IComparer<T>)
  private
    FCompare: TComparison<T>;
  public
    class function Default: IComparer<T>; static;
    class function Construct(const Comparison: TComparison<T>): IComparer<T>; static;
    function Compare(const Left, Right: T): Integer; virtual;
  end;
  TEqualityComparer<T> = class(TInterfacedObject, IEqualityComparer<T>)
  private
    FEquals: TEqualityComparison<T>;
    FHash: THasher<T>;
  public
    class function Default: IEqualityComparer<T>; static;
    class function Construct(const EqualityComparison: TEqualityComparison<T>; const Hasher: THasher<T>): IEqualityComparer<T>; static;
    function Equals(const Left, Right: T): Boolean; reintroduce; virtual;
    function GetHashCode(const Value: T): Integer; reintroduce; virtual;
  end;
function CompareValues<T>(const Left, Right: T): Integer; external name 'ps_compare_values';
function EqualValues<T>(const Left, Right: T): Boolean; external name 'ps_equal_values';
function HashValue<T>(const Value: T): Integer; external name 'ps_hash_value';
implementation
class function TComparer<T>.Default: IComparer<T>;
begin Result := TComparer<T>.Create end;
class function TComparer<T>.Construct(const Comparison: TComparison<T>): IComparer<T>;
var Comparer: TComparer<T>;
begin
  Comparer := TComparer<T>.Create;
  Comparer.FCompare := Comparison;
  Result := Comparer
end;
function TComparer<T>.Compare(const Left, Right: T): Integer;
begin
  if Assigned(FCompare) then Result := FCompare(Left, Right)
  else Result := CompareValues<T>(Left, Right)
end;
class function TEqualityComparer<T>.Default: IEqualityComparer<T>;
begin Result := TEqualityComparer<T>.Create end;
class function TEqualityComparer<T>.Construct(const EqualityComparison: TEqualityComparison<T>; const Hasher: THasher<T>): IEqualityComparer<T>;
var Comparer: TEqualityComparer<T>;
begin
  Comparer := TEqualityComparer<T>.Create;
  Comparer.FEquals := EqualityComparison;
  Comparer.FHash := Hasher;
  Result := Comparer
end;
function TEqualityComparer<T>.Equals(const Left, Right: T): Boolean;
begin
  if Assigned(FEquals) then Result := FEquals(Left, Right)
  else Result := EqualValues<T>(Left, Right)
end;
function TEqualityComparer<T>.GetHashCode(const Value: T): Integer;
begin
  if Assigned(FHash) then Result := FHash(Value)
  else Result := HashValue<T>(Value)
end;
end.
