unit SysCtl;
interface
uses UnixType;
function FpSysCtlByName(Name: PAnsiChar; Old: Pointer; OldSize: psize_t;
  NewData: Pointer; NewSize: size_t): Integer; external name 'ps_fp_sysctl';
implementation
end.
