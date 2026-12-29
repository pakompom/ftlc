unit System;
interface
type
  TGUID = packed record
    case Integer of
      0: (D1: LongWord; D2, D3: Word; D4: array[0..7] of Byte);
      1: (Data1: LongWord; Data2, Data3: Word; Data4: array[0..7] of Byte);
  end;
  PGUID = ^TGUID;
  TArray<T> = array of T;
implementation
end.
