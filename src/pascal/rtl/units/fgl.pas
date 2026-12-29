unit FGL;
{$mode objfpc}{$H+}
interface
uses SysUtils;
const MaxListSize = MaxInt div 4;
type
  EListError = class(Exception) end;
  generic TFPGListData<T> = array of T;
  generic TFPGListEnumerator<T> = class
  private
    FItems: ^specialize TFPGListData<T>;
    FCount: PInteger;
    FPosition: Integer;
    function GetCurrent: T;
  public
    constructor Create(var AItems: specialize TFPGListData<T>; var ACount: Integer);
    function MoveNext: Boolean;
    property Current: T read GetCurrent;
  end;
  generic TFPGList<T> = class
  private
    FItems: specialize TFPGListData<T>;
    FCount: Integer;
    function Get(Index: Integer): T;
    procedure Put(Index: Integer; const Item: T);
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    procedure SetCount(Value: Integer);
    procedure Grow;
    function GetFirst: T;
    function GetLast: T;
    procedure SetFirst(const Value: T);
    procedure SetLast(const Value: T);
  public
    destructor Destroy; override;
    function Add(const Item: T): Integer;
    procedure Insert(Index: Integer; const Item: T);
    procedure Delete(Index: Integer);
    function IndexOf(const Item: T): Integer;
    function Remove(const Item: T): Integer;
    function Extract(const Item: T): T;
    procedure Clear;
    function GetEnumerator: specialize TFPGListEnumerator<T>;
    property Items[Index: Integer]: T read Get write Put; default;
    property Count: Integer read FCount write SetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property First: T read GetFirst write SetFirst;
    property Last: T read GetLast write SetLast;
  end;
implementation
procedure ListIndexError;
begin raise EListError.Create('List index out of bounds') end;
constructor TFPGListEnumerator.Create(var AItems: specialize TFPGListData<T>; var ACount: Integer);
begin
  inherited Create;
  FItems := @AItems; FCount := @ACount; FPosition := -1
end;
function TFPGListEnumerator.MoveNext: Boolean;
begin Inc(FPosition); Result := FPosition < FCount^ end;
function TFPGListEnumerator.GetCurrent: T;
begin
  if (FPosition < 0) or (FPosition >= FCount^) then ListIndexError;
  Result := FItems^[FPosition]
end;
destructor TFPGList.Destroy;
begin Clear; inherited Destroy end;
function TFPGList.Get(Index: Integer): T;
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  Result := FItems[Index]
end;
procedure TFPGList.Put(Index: Integer; const Item: T);
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  FItems[Index] := Item
end;
function TFPGList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TFPGList.SetCapacity(Value: Integer);
begin
  if (Value < FCount) or (Value > MaxListSize) then raise EListError.Create('Invalid list capacity');
  SetLength(FItems,Value)
end;
procedure TFPGList.SetCount(Value: Integer);
var I: Integer;
begin
  if (Value < 0) or (Value > MaxListSize) then raise EListError.Create('Invalid list count');
  if Value > Length(FItems) then SetCapacity(Value);
  for I := Value to FCount-1 do FItems[I] := Default(T);
  FCount := Value
end;
procedure TFPGList.Grow;
var C, Delta: Integer;
begin
  C := Length(FItems);
  if C > 127 then Delta := C div 4
  else if C > 8 then Delta := 16
  else if C > 3 then Delta := 8
  else Delta := 4;
  if Delta > MaxListSize-C then Delta := MaxListSize-C;
  if Delta = 0 then raise EListError.Create('Invalid list capacity');
  SetCapacity(C+Delta)
end;
function TFPGList.Add(const Item: T): Integer;
begin
  if FCount = Length(FItems) then Grow;
  Result := FCount;
  FItems[FCount] := Item;
  Inc(FCount)
end;
procedure TFPGList.Insert(Index: Integer; const Item: T);
var I: Integer;
begin
  if (Index < 0) or (Index > FCount) then ListIndexError;
  if FCount = Length(FItems) then Grow;
  for I := FCount downto Index+1 do FItems[I] := FItems[I-1];
  FItems[Index] := Item;
  Inc(FCount)
end;
procedure TFPGList.Delete(Index: Integer);
var I, C: Integer;
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  Dec(FCount);
  for I := Index to FCount-1 do FItems[I] := FItems[I+1];
  FItems[FCount] := Default(T);
  C := Length(FItems);
  if (C > 256) and (FCount < C div 4) then SetCapacity(C div 2)
end;
function TFPGList.IndexOf(const Item: T): Integer;
begin
  Result := 0;
  while Result < FCount do begin
    if not (FItems[Result] <> Item) then Exit;
    Inc(Result)
  end;
  Result := -1
end;
function TFPGList.Remove(const Item: T): Integer;
begin Result := IndexOf(Item); if Result >= 0 then Delete(Result) end;
function TFPGList.Extract(const Item: T): T;
var Index: Integer;
begin
  // FGL's Extract searches the stored representation, whereas IndexOf uses
  // the element comparison operator. Transfer ownership with typed assignment.
  Index := 0;
  while Index < FCount do begin
    if CompareMem(@FItems[Index],@Item,SizeOf(T)) then Break;
    Inc(Index)
  end;
  if Index = FCount then Result := Default(T)
  else begin Result := FItems[Index]; Delete(Index) end
end;
procedure TFPGList.Clear;
begin SetCount(0); SetCapacity(0) end;
function TFPGList.GetFirst: T;
begin if FCount = 0 then Result := Default(T) else Result := FItems[0] end;
function TFPGList.GetLast: T;
begin if FCount = 0 then Result := Default(T) else Result := FItems[FCount-1] end;
procedure TFPGList.SetFirst(const Value: T);
begin Put(0,Value) end;
procedure TFPGList.SetLast(const Value: T);
begin Put(FCount-1,Value) end;
function TFPGList.GetEnumerator: specialize TFPGListEnumerator<T>;
begin Result := specialize TFPGListEnumerator<T>.Create(FItems,FCount) end;
end.
