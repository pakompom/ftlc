unit Sockets;
interface
function HToNS(Value: Word): Word; inline;
function HToNL(Value: Cardinal): Cardinal; inline;
function NToHS(Value: Word): Word; inline;
function NToHL(Value: Cardinal): Cardinal; inline;
implementation
function HToNS(Value: Word): Word; begin Result := NtoBE(Value) end;
function HToNL(Value: Cardinal): Cardinal; begin Result := NtoBE(Value) end;
function NToHS(Value: Word): Word; begin Result := BEtoN(Value) end;
function NToHL(Value: Cardinal): Cardinal; begin Result := BEtoN(Value) end;
end.
