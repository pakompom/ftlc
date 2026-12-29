unit SyncObjs;
interface
const INFINITE = $FFFFFFFF;
type
  TCriticalSection = class(TObject)
  private
    FLock: TRTLCriticalSection;
  public
    constructor Create;
    destructor Destroy; override;
    procedure Enter;
    procedure Leave;
    procedure Acquire;
    procedure Release;
    function TryEnter: Boolean;
  end;
implementation
constructor TCriticalSection.Create;
begin inherited Create; InitCriticalSection(FLock) end;
destructor TCriticalSection.Destroy;
begin DoneCriticalSection(FLock); inherited Destroy end;
procedure TCriticalSection.Enter;
begin EnterCriticalSection(FLock) end;
procedure TCriticalSection.Leave;
begin LeaveCriticalSection(FLock) end;
procedure TCriticalSection.Acquire;
begin EnterCriticalSection(FLock) end;
procedure TCriticalSection.Release;
begin LeaveCriticalSection(FLock) end;
function TCriticalSection.TryEnter: Boolean;
begin Result := TryEnterCriticalSection(FLock) <> 0 end;
end.
