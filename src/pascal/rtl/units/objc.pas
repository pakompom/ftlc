unit ObjC;
interface

type
  ObjCBOOL = Boolean;
  PObjCBOOL = ^ObjCBOOL;
  TObjC_Class = record end;
  PObjC_Class = ^TObjC_Class;
  _Class = PObjC_Class;
  objc_object = record
    isa, superclass: PObjC_Class;
  end;
  id = ^objc_object;
  PObjC_Object = id;
  Pid = ^id;
  _fpc_objc_sel_type = record end;
  SEL = ^_fpc_objc_sel_type;

implementation
end.
