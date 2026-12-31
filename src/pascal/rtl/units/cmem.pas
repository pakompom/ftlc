unit CMem;
interface

{ System already uses the C allocator. Share its heap accounting as well. }
const LibName = 'c';
function Malloc(Bytes: PtrUInt): Pointer; cdecl; external name 'ps_malloc';
function CAlloc(Count, Width: PtrUInt): Pointer; cdecl; external name 'ps_calloc';
function ReAlloc(P: Pointer; Bytes: PtrUInt): Pointer; cdecl; external name 'ps_reallocate';
procedure Free(P: Pointer); cdecl; external name 'ps_dealloc';
function MSize(P: Pointer): PtrUInt; cdecl; external name 'ps_block_size';

implementation
end.
