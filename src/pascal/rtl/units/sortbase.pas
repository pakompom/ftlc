unit SortBase;
{$mode objfpc}
interface

type
  TListSortComparer_NoContext = function(A, B: Pointer): Integer;
  TListSortComparer_Context = function(A, B, Context: Pointer): Integer;
  TListSortCustomItemExchanger_Context = procedure(A, B, Context: Pointer);
  TPtrListSorter_NoContext = procedure(Data: PPointer; N: SizeUInt; Compare: TListSortComparer_NoContext);
  TPtrListSorter_Context = procedure(Data: PPointer; N: SizeUInt; Compare: TListSortComparer_Context; Context: Pointer);
  TItemListSorter_NoContext = procedure(Data: Pointer; N, Size: SizeUInt; Compare: TListSortComparer_NoContext);
  TItemListSorter_Context = procedure(Data: Pointer; N, Size: SizeUInt; Compare: TListSortComparer_Context; Context: Pointer);
  TItemListSorter_CustomItemExchanger_Context = procedure(Data: Pointer; N, Size: SizeUInt;
    Compare: TListSortComparer_Context; Exchange: TListSortCustomItemExchanger_Context; Context: Pointer);
  PSortingAlgorithm = ^TSortingAlgorithm;
  TSortingAlgorithm = record
    PtrListSorter_NoContextComparer: TPtrListSorter_NoContext;
    PtrListSorter_ContextComparer: TPtrListSorter_Context;
    ItemListSorter_ContextComparer: TItemListSorter_Context;
    ItemListSorter_CustomItemExchanger_ContextComparer: TItemListSorter_CustomItemExchanger_Context;
  end;

procedure QuickSort_PtrList_NoContext(Data: PPointer; N: SizeUInt; Compare: TListSortComparer_NoContext);
procedure QuickSort_PtrList_Context(Data: PPointer; N: SizeUInt; Compare: TListSortComparer_Context; Context: Pointer);
procedure QuickSort_ItemList_Context(Data: Pointer; N, Size: SizeUInt; Compare: TListSortComparer_Context; Context: Pointer);
procedure QuickSort_ItemList_CustomItemExchanger_Context(Data: Pointer; N, Size: SizeUInt;
  Compare: TListSortComparer_Context; Exchange: TListSortCustomItemExchanger_Context; Context: Pointer);

const
  QuickSort: TSortingAlgorithm = (
    PtrListSorter_NoContextComparer: @QuickSort_PtrList_NoContext;
    PtrListSorter_ContextComparer: @QuickSort_PtrList_Context;
    ItemListSorter_ContextComparer: @QuickSort_ItemList_Context;
    ItemListSorter_CustomItemExchanger_ContextComparer: @QuickSort_ItemList_CustomItemExchanger_Context
  );
var DefaultSortingAlgorithm: PSortingAlgorithm = @QuickSort;

implementation

procedure Sort(Data: PByte; N, Size: SizeUInt; Pointers: Boolean; Plain: TListSortComparer_NoContext; Compare: TListSortComparer_Context;
  Exchange: TListSortCustomItemExchanger_Context; Context: Pointer);
var
  Small: array[0..63] of Byte;
  Large: array of Byte;
  Temp: Pointer;

  function Less(A, B: PByte): Boolean;
  begin
    if Assigned(Plain) then Result := Plain(PPointer(A)^, PPointer(B)^) < 0
    else if Pointers then Result := Compare(PPointer(A)^, PPointer(B)^, Context) < 0
    else Result := Compare(A, B, Context) < 0
  end;

  procedure Swap(A, B: PByte);
  begin
    if Assigned(Exchange) then Exchange(A, B, Context)
    else begin
      Move(A^, Temp^, Size);
      Move(B^, A^, Size);
      Move(Temp^, B^, Size)
    end
  end;

  procedure Partition(L, R: SizeInt);
  var I, J: SizeInt; A, B, Pivot: PByte;
  begin
    while R - L >= 8 do begin
      I := L;
      J := R;
      Pivot := Data + (L + (R - L) div 2) * Size;
      repeat
        while Less(Data + I * Size, Pivot) do Inc(I);
        while Less(Pivot, Data + J * Size) do Dec(J);
        if I <= J then begin
          if I < J then begin
            A := Data + I * Size;
            B := Data + J * Size;
            Swap(A, B);
            // Keep the pivot in the array even for custom element layouts.
            if Pivot = A then Pivot := B
            else if Pivot = B then Pivot := A
          end;
          Inc(I);
          Dec(J)
        end
      until I > J;
      if J - L < R - I then begin
        Partition(L, J);
        L := I
      end else begin
        Partition(I, R);
        R := J
      end
    end;
    // Finish short partitions without more recursive calls.
    for I := L + 1 to R do begin
      J := I;
      while J > L do begin
        A := Data + J * Size;
        B := A - Size;
        if not Less(A, B) then Break;
        Swap(A, B);
        Dec(J)
      end
    end
  end;

begin
  if (N < 2) or (Size = 0) then Exit;
  Temp := @Small;
  if (Size > SizeOf(Small)) and not Assigned(Exchange) then begin
    SetLength(Large, Size);
    Temp := @Large[0]
  end;
  Partition(0, N - 1)
end;

procedure QuickSort_PtrList_NoContext(Data: PPointer; N: SizeUInt; Compare: TListSortComparer_NoContext);
begin Sort(PByte(Data), N, SizeOf(Pointer), True, Compare, nil, nil, nil) end;
procedure QuickSort_PtrList_Context(Data: PPointer; N: SizeUInt; Compare: TListSortComparer_Context; Context: Pointer);
begin Sort(PByte(Data), N, SizeOf(Pointer), True, nil, Compare, nil, Context) end;
procedure QuickSort_ItemList_Context(Data: Pointer; N, Size: SizeUInt; Compare: TListSortComparer_Context; Context: Pointer);
begin Sort(Data, N, Size, False, nil, Compare, nil, Context) end;
procedure QuickSort_ItemList_CustomItemExchanger_Context(Data: Pointer; N, Size: SizeUInt;
  Compare: TListSortComparer_Context; Exchange: TListSortCustomItemExchanger_Context; Context: Pointer);
begin Sort(Data, N, Size, False, nil, Compare, Exchange, Context) end;

end.
