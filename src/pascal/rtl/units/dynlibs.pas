unit DynLibs;
interface
type TLibHandle = PtrUInt;
const NilHandle = 0;
function LoadLibrary(const Name: string): TLibHandle; external name 'ps_load_library';
function GetProcedureAddress(Handle: TLibHandle; const Name: string): Pointer; external name 'ps_get_proc';
function UnloadLibrary(Handle: TLibHandle): Boolean; external name 'ps_unload_library';
implementation
end.
