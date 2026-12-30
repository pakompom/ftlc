unit EventLog;
interface
uses Classes, SysUtils;
type
  TLogType = (ltSystem, ltFile, ltStdOut, ltStdErr);
  TEventLog = class(TComponent)
  private
    FStream: TFileStream;
    FOpened: string;
  protected
    function FormatLogMessage(EventType: TEventType; const Msg: string): string; virtual;
  public
    LogType: TLogType;
    FileName, Identification, TimeStampFormat: string;
    AppendContent, Paused: Boolean;
    EventFilter: TEventTypes;
    DefaultEventType: TEventType;
    constructor Create(AOwner: TComponent); override;
    destructor Destroy; override;
    procedure Log(EventType: TEventType; const Msg: string); overload;
    procedure Log(const Msg: string); overload;
    procedure Info(const Msg: string);
    procedure Warning(const Msg: string);
    procedure Error(const Msg: string);
    procedure Debug(const Msg: string);
  end;
implementation
procedure SystemLog(Priority: Integer; const Line: string); external name 'ps_system_log';
constructor TEventLog.Create(AOwner: TComponent);
begin
  inherited Create(AOwner);
  EventFilter := [etCustom..etDebug];
  Identification := ChangeFileExt(ExtractFileName(ParamStr(0)),'');
  FileName := ChangeFileExt(ParamStr(0),'.log');
  TimeStampFormat := 'yyyy-mm-dd hh:nn:ss.zzz'
end;
destructor TEventLog.Destroy;
begin FStream.Free; inherited Destroy end;
function TEventLog.FormatLogMessage(EventType: TEventType; const Msg: string): string;
const Labels: array[TEventType] of string = ('Custom','Info','Warning','Error','Debug');
begin
  Result := Identification + ' [' + FormatDateTime(TimeStampFormat,Now) +
            ' ' + Labels[EventType] + '] ' + Msg
end;
procedure TEventLog.Log(EventType: TEventType; const Msg: string);
const Priority: array[TEventType] of Integer = (5,6,4,3,7);
var Line: string;
begin
  if Paused or not (EventType in EventFilter) then Exit;
  Line := FormatLogMessage(EventType,Msg);
  case LogType of
    ltStdOut: WriteLn(Line);
    ltStdErr: WriteLn(StdErr,Line);
    ltFile:
      begin
        if FOpened <> FileName then FreeAndNil(FStream);
        if FStream = nil then begin
          if AppendContent and FileExists(FileName) then begin
            FStream := TFileStream.Create(FileName,fmOpenWrite);
            FStream.Position := FStream.Size
          end else FStream := TFileStream.Create(FileName,fmCreate);
          FOpened := FileName
        end;
        Line := Line + LineEnding;
        FStream.WriteBuffer(Line[1],Length(Line))
      end;
    ltSystem: SystemLog(Priority[EventType],Line)
  end
end;
procedure TEventLog.Log(const Msg: string);
begin Log(DefaultEventType,Msg) end;
procedure TEventLog.Info(const Msg: string);
begin Log(etInfo,Msg) end;
procedure TEventLog.Warning(const Msg: string);
begin Log(etWarning,Msg) end;
procedure TEventLog.Error(const Msg: string);
begin Log(etError,Msg) end;
procedure TEventLog.Debug(const Msg: string);
begin Log(etDebug,Msg) end;
end.
