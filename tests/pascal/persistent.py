"""Pascal persistent assignment, component ownership and Classes event types."""

from pascal.support import check, reject


def test_persistent_assignment(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Assignment;
{$mode delphi}
uses Classes, SysUtils;
type TStamp = class(TPersistent)
    Owner: TPersistent;
    function GetOwner: TPersistent; override;
    procedure AssignTo(Dest: TPersistent); override;
  end;
function TStamp.GetOwner: TPersistent;
begin Result := Owner end;
procedure TStamp.AssignTo(Dest: TPersistent);
begin
  if Dest is TStrings then TStrings(Dest).Add('stamp')
  else inherited AssignTo(Dest)
end;
var P: TPersistent; L: TStringList; S: TStamp; O: TComponent;
begin
  L := TStringList.Create; S := TStamp.Create; O := TComponent.Create(nil); P := L;
  S.Owner := O; WriteLn(S.GetNamePath);
  O.Name := 'Root'; WriteLn(S.GetNamePath);
  P.Assign(S); WriteLn(P.GetNamePath,' ',L.CommaText);
  try O.Assign(S) except on E:EConvertError do WriteLn(E.Message) end;
  try P.Assign(nil) except on E:EConvertError do WriteLn(E.Message) end;
  try P.Assign(O) except on E:EConvertError do WriteLn(E.Message) end;
  O.Free; S.Free; L.Free
end.
""", "TStamp\nRoot.TStamp\nTStringList stamp\n"
     "Cannot assign a TStamp to a TComponent\n"
     "Cannot assign a Nil to a TStringList\n"
     "Cannot assign a TComponent to a TStringList\n", flags=flags)
    for member in ("AssignTo(P)", "GetOwner"):
        reject(compiler, work, f"""
program Visibility;
uses Classes;
var P: TPersistent;
begin P := TPersistent.Create; P.{member} end.
""", "cannot access protected member")


def test_collection_items(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Collections;
{$mode objfpc}{$H+}
uses Classes;
type
  TEntry = class(TCollectionItem)
  public
    Value: Integer;
    procedure Assign(Source: TPersistent); override;
  end;
  TEntries = class(TCollection)
  public
    Updates, Added, Removed, Deleted: Integer;
    procedure Update(Item: TCollectionItem); override;
    procedure Notify(Item: TCollectionItem; Action: TCollectionNotification); override;
  end;
procedure TEntry.Assign(Source: TPersistent);
begin Value := TEntry(Source).Value end;
procedure TEntries.Update(Item: TCollectionItem);
begin Inc(Updates) end;
procedure TEntries.Notify(Item: TCollectionItem; Action: TCollectionNotification);
begin
  case Action of
    cnAdded: Inc(Added);
    cnExtracting: Inc(Removed);
    cnDeleting: Inc(Deleted)
  end
end;
var A: TEntries; B: TOwnedCollection; E: TCollectionItem;
begin
  A := TEntries.Create(TEntry);
  B := TOwnedCollection.Create(A,TEntry);
  A.BeginUpdate;
  TEntry(A.Add).Value := 42;
  TEntry(A.Insert(0)).Value := 5;
  A.EndUpdate;
  WriteLn(A.Updates, ' ', A.Added, ' ', A.FindItemID(0).Index);
  B.Assign(A);
  A.Items[1] := A.Items[0];
  E := A.Items[1];
  E.Collection := B;
  E.Index := 0;
  WriteLn(B.Owner = A, ' ', E.ID, ' ', E.GetNamePath);
  for E in B do WriteLn(TEntry(E).Value);
  A.Delete(0);
  WriteLn(A.Add.ID, ' ', A.Removed, ' ', A.Deleted, ' ', A.Updates);
  B.Free;
  A.Free
end.
""", "1 2 1\nTRUE 2 TOwnedCollection[0]\n5\n5\n42\n2 2 1 4\n", flags=flags)


def test_persistent_recall(compiler, work):
    check(compiler, work, """
program Recall;
{$mode delphi}
uses Classes;
var Source: TStringList; Saved: TRecall;
begin
  Source := TStringList.Create;
  Source.Delimiter := ':';
  Source.Add('one');
  Saved := TRecall.Create(TStringList.Create, Source);
  Source.Add('two');
  Saved.Store;
  Source.Clear;
  Source.Delimiter := ',';
  Saved.Free;
  WriteLn(Source.DelimitedText);
  Saved := TRecall.Create(TStringList.Create,Source);
  Saved.Forget;
  Source.Clear;
  Saved.Free;
  WriteLn(Source.Count);
  Source.Free
end.
""", "one:two\n0\n")


def test_component_ownership(compiler, work):
    check(compiler, work, """
program Ownership;
{$mode delphi}
uses Classes, SysUtils;
type TWatch = class(TComponent)
  protected
    function OwnerSeen: TPersistent;
    procedure Notification(Child: TComponent; Operation: TOperation); override;
  public
    destructor Destroy; override;
  end;
function TWatch.OwnerSeen: TPersistent;
begin Result := GetOwner end;
procedure TWatch.Notification(Child: TComponent; Operation: TOperation);
begin
  if (Operation = opRemove) and (Child <> Self) then Write('-',Name,':',Child.Name);
  inherited Notification(Child,Operation)
end;
destructor TWatch.Destroy;
begin Write('!',Name,Ord(csDestroying in ComponentState),Ord(Owner = nil)); inherited Destroy end;
var A,B,O,W: TWatch; C: TComponent;
begin
  O := TWatch.Create(nil); O.Name := 'owner';
  A := TWatch.Create(O); A.Name := 'first';
  B := TWatch.Create(O); B.Name := 'second';
  W := TWatch.Create(nil); W.Name := 'watcher';
  B.ComponentIndex := -3;
  A.SetSubComponent(True);
  A.Tag := 17;
  for C in O do Write(C.Name,' ',C.ComponentIndex,' ',C.Tag,';');
  WriteLn;
  WriteLn(O.FindComponent('FIRST') = A,' ',A.OwnerSeen = O,' ',csSubComponent in A.ComponentStyle);
  try A.Name := 'SECOND' except on E:EComponentError do WriteLn(E.Message) end;
  try A.Name := 'bad name' except on E:EComponentError do WriteLn(E.Message) end;
  A.FreeNotification(W);
  A.FreeNotification(W);
  B.FreeNotification(W);
  B.RemoveFreeNotification(W);
  A.Free;
  WriteLn;
  O.Free;
  W.Free;
  WriteLn
end.
""", "second 0 0;first 1 17;\nTRUE TRUE TRUE\n"
     'Duplicate name: A component named "SECOND" already exists\n'
     '"bad name" is not a valid component name\n'
     "!first10-watcher:first-owner:first-second:first\n"
     "!owner11!second11!watcher11\n", flags=("--separate",))


def test_class_registry(compiler, work):
    check(compiler, work, """
program Registry;
{$mode objfpc}{$H+}
uses SysUtils, Classes, TypInfo;
type TBase = class(TPersistent);
  TLeaf = class(TBase);
  TNode = class(TComponent)
  private FData: TOwnedCollection;
  published property Data: TOwnedCollection read FData;
  end;
var N: TNode;
begin
  WriteLn(Assigned(GetClass('TBase')),' ',Assigned(GetClass('TPersistent')),' ',Assigned(GetClass('TComponent')));
  RegisterClass(TLeaf);
  RegisterClass(TLeaf);
  WriteLn(GetClass('tleaf')=TLeaf,' ',GetClass('TBase')=TBase,' ',Assigned(GetClass('TPersistent')));
  UnregisterClass(TLeaf);
  WriteLn(Assigned(GetClass('TLeaf')),' ',Assigned(GetClass('TBase')));
  N:=TNode.Create(nil);
  N.Name:='Node'; N.FData:=TOwnedCollection.Create(N,TCollectionItem);
  WriteLn(N.Data.GetNamePath);
  N.FData.Free;
  N.Free
end.
""", "FALSE FALSE FALSE\nTRUE TRUE TRUE\nFALSE TRUE\nNode.Data\n")


def test_streamed_children(compiler, work):
    check(compiler, work, """
program StreamChildren;
{$mode objfpc}{$H+}
uses Classes;
type
  TFolder = class(TComponent)
    procedure Show(Child: TComponent);
    procedure Visit;
  end;
  TRecursive = class(TFolder)
    procedure GetChildren(Proc: TGetChildProc; Root: TComponent); override;
  end;
procedure TFolder.Show(Child: TComponent);
begin Write(Child.Name) end;
procedure TFolder.Visit;
begin GetChildren(@Show, Self); WriteLn('.') end;
procedure TRecursive.GetChildren(Proc: TGetChildProc; Root: TComponent);
var Child: TComponent;
begin
  inherited;
  for Child in Root do if csSubComponent in Child.ComponentStyle then Proc(Child)
end;
procedure Probe(F: TFolder);
var Child: TComponent;
begin
  Child := TComponent.Create(F); Child.Name := 'Visible'; Child.SetSubComponent(True);
  TComponent.Create(F).Name := 'Hidden';
  F.Visit;
  F.Free
end;
begin
  ReadDependencyBarrier;
  WriteLn(SizeOf(TVisibilityClass),' ',SizeOf(TVisibilityClasses));
  Probe(TFolder.Create(nil));
  Probe(TRecursive.Create(nil))
end.
""", "1 4\n.\nVisible.\n")


def test_component_interfaces(compiler, work):
    source = """
program ComponentInterfaces;
{$mode objfpc}{$H+}
uses Classes, SysUtils;
type
  IListener = interface
    ['{78B4C06D-E424-4826-9CC9-04199B9F52FD}']
    function Value: Integer;
  end;
  TListener = class(TComponent, IListener)
  public
    function Value: Integer;
    destructor Destroy; override;
  end;
function TListener.Value: Integer;
begin Result := 42 end;
destructor TListener.Destroy;
begin WriteLn('destroy'); inherited Destroy end;
var Owner: TComponent; L: TListener; I: IListener; U: IUnknown;
begin
  Owner := TComponent.Create(nil);
  L := TListener.Create(Owner);
  U := L;
  if not Supports(U,IListener,I) then Halt(1);
  WriteLn(I.Value,' ',U._AddRef,' ',U._Release);
  U := nil; I := nil;
  WriteLn(Owner.ComponentCount);
  Owner.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 -1 -1\n1\ndestroy\n", flags=flags)


def test_classes_event_types(compiler, work):
    check(compiler, work, """
program InputTypes;
{$mode objfpc}{$H+}
uses Classes;
var State: Classes.TShiftState; A: Classes.TAlignment; LR:TLeftRight; V:TTopBottom;
    P: TPersistentClass; C: TComponentClass; S: TStringsClass; X:TComponent;
begin
  State := [Classes.ssShift,ssAlt,ssCommand,ssTriple];
  Include(State,ssCtrl);
  A := Classes.taCenter;
  LR := taRightJustify;
  V := taAlignBottom;
  WriteLn(SizeOf(A),' ',Ord(A),' ',SizeOf(LR),' ',Ord(LR),' ',Ord(V));
  WriteLn(SizeOf(State),' ',Ord(ssTriple),' ',Ord(High(TShiftStateEnum)),' ',ssMeta in State,' ',ssRight in State);
  P := TComponent; S := TStringList; C := TComponent;
  X := C.Create(nil);
  WriteLn(P.ClassName,' ',S.InheritsFrom(TPersistent),' ',X.ClassName);
  X.Free;
  try raise EInvalidOperation.Create('bad action') except on E:EInvalidOperation do WriteLn(E.Message) end
end.
""", "4 2 4 1 1\n4 14 20 TRUE FALSE\nTComponent TRUE TComponent\nbad action\n")


def test_component_registration(compiler, work):
    check(compiler, work, """
program RegisterTest;
{$mode objfpc}{$H+}
uses Classes;
type MyClass = class(TComponent);
procedure OnRegister(const Page: string; Components: array of TComponentClass);
begin WriteLn(Page,' ',Length(Components),' ',Components[1].ClassName) end;
begin
  RegisterComponents('one',[TComponent]);
  RegisterComponentsProc := @OnRegister;
  RegisterComponents('two',[TComponent,MyClass]);
end.
""", "two 2 MyClass\n")
