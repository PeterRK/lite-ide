/**************************************************************************
** This file is part of LiteIDE
**
** Copyright (c) 2011-2017 LiteIDE. All rights reserved.
**
** This library is free software; you can redistribute it and/or
** modify it under the terms of the GNU Lesser General Public
** License as published by the Free Software Foundation; either
** version 2.1 of the License, or (at your option) any later version.
**
** This library is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
** Lesser General Public License for more details.
**
** In addition, as a special exception,  that plugins developed for LiteIDE,
** are allowed to remain closed sourced and can be distributed under any license .
** These rights are included in the file LGPL_EXCEPTION.txt in this package.
**
**************************************************************************/
// Module: dlvtypes.h
// Creator: visualfc <visualfc@gmail.com>

#ifndef DLVTYPES_H
#define DLVTYPES_H

#include <QVariant>
#include <QSharedPointer>

/*
type Function struct {
    // Name is the function name.
    Name   string `json:"name"`
    Value  uint64 `json:"value"`
    Type   byte   `json:"type"`
    GoType uint64 `json:"goType"`
}
*/
struct Function
{
    Function() : Value(0),Type(0),GoType(0)
    {
    }
    void fromMap(const QVariantMap &map)
    {
        Name = map["name"].toString();
        Value = map["value"].value<quint64>();
        Type = map["type"].value<qint8>();
        GoType = map["goType"].value<quint64>();
    }
    QString Name;
    quint64 Value;
    qint8 Type;
    quint64 GoType;
};
typedef QSharedPointer<Function> FunctionPointer;

/*
// Variable describes a variable.
type Variable struct {
    // Name of the variable or struct member
    Name string `json:"name"`
    // Address of the variable or struct member
    Addr uintptr `json:"addr"`
    // Only the address field is filled (result of evaluating expressions like &<expr>)
    OnlyAddr bool `json:"onlyAddr"`
    // Go type of the variable
    Type string `json:"type"`
    // Type of the variable after resolving any typedefs
    RealType string `json:"realType"`

    Kind reflect.Kind `json:"kind"`

    //Strings have their length capped at proc.maxArrayValues, use Len for the real length of a string
    //Function variables will store the name of the function in this field
    Value string `json:"value"`

    // Number of elements in an array or a slice, number of keys for a map, number of struct members for a struct, length of strings
    Len int64 `json:"len"`
    // Cap value for slices
    Cap int64 `json:"cap"`

    // Array and slice elements, member fields of structs, key/value pairs of maps, value of complex numbers
    // The Name field in this slice will always be the empty string except for structs (when it will be the field name) and for complex numbers (when it will be "real" and "imaginary")
    // For maps each map entry will have to items in this slice, even numbered items will represent map keys and odd numbered items will represent their values
    // This field's length is capped at proc.maxArrayValues for slices and arrays and 2*proc.maxArrayValues for maps, in the circumnstances where the cap takes effect len(Children) != Len
    // The other length cap applied to this field is related to maximum recursion depth, when the maximum recursion depth is reached this field is left empty, contrary to the previous one this cap also applies to structs (otherwise structs will always have all their member fields returned)
    Children []Variable `json:"children"`

    // Unreadable addresses will have this field set
    Unreadable string `json:"unreadable"`
}
*/
/*
type VariableFlags uint16

const (
    // VariableEscaped is set for local variables that escaped to the heap
    //
    // The compiler performs escape analysis on local variables, the variables
    // that may outlive the stack frame are allocated on the heap instead and
    // only the address is recorded on the stack. These variables will be
    // marked with this flag.
    VariableEscaped = (1 << iota)

    // VariableShadowed is set for local variables that are shadowed by a
    // variable with the same name in another scope
    VariableShadowed

    // VariableConstant means this variable is a constant value
    VariableConstant

    // VariableArgument means this variable is a function argument
    VariableArgument

    // VariableReturnArgument means this variable is a function return value
    VariableReturnArgument
)

// Variable describes a variable.
type Variable struct {
    // Name of the variable or struct member
    Name string `json:"name"`
    // Address of the variable or struct member
    Addr uintptr `json:"addr"`
    // Only the address field is filled (result of evaluating expressions like &<expr>)
    OnlyAddr bool `json:"onlyAddr"`
    // Go type of the variable
    Type string `json:"type"`
    // Type of the variable after resolving any typedefs
    RealType string `json:"realType"`

    Flags VariableFlags `json:"flags"`

    Kind reflect.Kind `json:"kind"`

    //Strings have their length capped at proc.maxArrayValues, use Len for the real length of a string
    //Function variables will store the name of the function in this field
    Value string `json:"value"`

    // Number of elements in an array or a slice, number of keys for a map, number of struct members for a struct, length of strings
    Len int64 `json:"len"`
    // Cap value for slices
    Cap int64 `json:"cap"`

    // Array and slice elements, member fields of structs, key/value pairs of maps, value of complex numbers
    // The Name field in this slice will always be the empty string except for structs (when it will be the field name) and for complex numbers (when it will be "real" and "imaginary")
    // For maps each map entry will have to items in this slice, even numbered items will represent map keys and odd numbered items will represent their values
    // This field's length is capped at proc.maxArrayValues for slices and arrays and 2*proc.maxArrayValues for maps, in the circumstances where the cap takes effect len(Children) != Len
    // The other length cap applied to this field is related to maximum recursion depth, when the maximum recursion depth is reached this field is left empty, contrary to the previous one this cap also applies to structs (otherwise structs will always have all their member fields returned)
    Children []Variable `json:"children"`

    // Base address of arrays, Base address of the backing array for slices (0 for nil slices)
    // Base address of the backing byte array for strings
    // address of the struct backing chan and map variables
    // address of the function entry point for function variables (0 for nil function pointers)
    Base uintptr `json:"base"`

    // Unreadable addresses will have this field set
    Unreadable string `json:"unreadable"`

    // LocationExpr describes the location expression of this variable's address
    LocationExpr string
    // DeclLine is the line number of this variable's declaration
    DeclLine int64
}
*/

typedef enum _VariableFlags {
    VariableEscaped = 1,
    VariableShadowed = 2,
    VariableConstant = 4,
    VariableArgument = 8,
    VariableReturnArgument = 16,
} VariableFlags;

struct Variable
{
    Variable()
        : Addr(0), OnlyAddr(false),Kind(0),Len(0),Cap(0)
    {
    }

    QString Name;
    quintptr Addr;
    bool OnlyAddr;
    QString Type;
    QString RealType;
    quint16 Flags;
    quint64 Kind;
    QString Value;
    qint64 Len;
    qint64 Cap;
    QList<Variable> Children;
    quintptr Base;
    QString Unreadable;
    QString LocationExpr;
    qint64 DeclLine;

    void fromMap(const QVariantMap &map)
    {
        Name = map["name"].toString();
        Addr = map["addr"].value<quintptr>();
        OnlyAddr = map["onlyAddr"].toBool();
        Type = map["type"].toString();
        RealType = map["realType"].toString();
        Flags = map["flags"].value<quint16>();
        Kind = map["kind"].value<quint64>();
        Value = map["value"].toString();
        Len = map["len"].value<qint64>();
        Cap = map["cap"].value<qint64>();
        foreach (QVariant m, map["children"].toList()) {
            Variable v;
            v.fromMap(m.toMap());
            Children.push_back(v);
        }
        Base = map["base"].value<quintptr>();
        Unreadable = map["unreadable"].toString();
        LocationExpr = map["LocationExpr"].toString();
        DeclLine = map["DeclLine"].value<qint64>();
    }
};
typedef QSharedPointer<Variable> VariablePointer;

/*
type EvalScope struct {
    GoroutineID int
    Frame       int
}
*/

struct EvalScope
{
    EvalScope(qint64 gid = -1, qint64 frame = 0, qint64 deferredcall = 0) : GoroutineID(gid), Frame(frame), DeferredCall(deferredcall)
    {
    }
    qint64 GoroutineID;
    qint64 Frame;
    qint64 DeferredCall;
    QVariantMap toMap() const
    {
        QVariantMap map;
        map["GoroutineID"] = GoroutineID;
        map["Frame"] = Frame;
        map["DeferredCall"] = DeferredCall;
        return map;
    }
};
typedef QSharedPointer<EvalScope> EvalScopePointer;

/*
// LoadConfig describes how to load values from target's memory
type LoadConfig struct {
    // FollowPointers requests pointers to be automatically dereferenced.
    FollowPointers bool
    // MaxVariableRecurse is how far to recurse when evaluating nested types.
    MaxVariableRecurse int
    // MaxStringLen is the maximum number of bytes read from a string
    MaxStringLen int
    // MaxArrayValues is the maximum number of elements read from an array, a slice or a map.
    MaxArrayValues int
    // MaxStructFields is the maximum number of fields read from a struct, -1 will read all fields.
    MaxStructFields int
}

    LongLoadConfig  = api.LoadConfig{true, 1, 64, 64, -1}
    ShortLoadConfig = api.LoadConfig{false, 0, 64, 0, 3}

*/

struct LoadConfig
{
    LoadConfig(bool followPointers=false, qint64 maxVariableRecurse = 0, qint64 maxStringLen = 64, qint64 maxArrayValues = 64,qint64 maxStructFields = 3)
        : FollowPointers(followPointers),
          MaxVariableRecurse(maxVariableRecurse),
          MaxStringLen(maxStringLen),
          MaxArrayValues(maxArrayValues),
          MaxStructFields(maxStructFields)
    {
    }

    bool FollowPointers;
    qint64 MaxVariableRecurse;
    qint64 MaxStringLen;
    qint64 MaxArrayValues;
    qint64 MaxStructFields;

    static LoadConfig Long128(int recurse = 3)
    {
        static LoadConfig lc(true,recurse,128,128,-1);
        return lc;
    }
    static LoadConfig Long()
    {
        static LoadConfig lc(true,1,64,64,-1);
        return lc;
    }
    static LoadConfig Short()
    {
        static LoadConfig lc(false,0,64,0,3);
        return lc;
    }
    void fromMap(const QVariantMap &map)
    {
        FollowPointers = map["FollowPointers"].toBool();
        MaxVariableRecurse = map["MaxVariableRecurse"].value<quint64>();
        MaxStringLen = map["MaxStringLen"].value<quint64>();
        MaxArrayValues = map["MaxArrayValues"].value<quint64>();
        MaxStructFields = map["MaxStructFields"].value<quint64>();
    }
    QVariantMap toMap() const
    {
        QVariantMap map;
        map["FollowPointers"] = FollowPointers;
        map["MaxVariableRecurse"] = MaxVariableRecurse;
        map["MaxStringLen"] = MaxStringLen;
        map["MaxArrayValues"] = MaxArrayValues;
        map["MaxStructFields"] = MaxStructFields;
        return map;
    }
};
typedef QSharedPointer<LoadConfig> LoadConfigPointer;


/*
// Breakpoint addresses a location at which process execution may be
// suspended.
type Breakpoint struct {
    // ID is a unique identifier for the breakpoint.
    ID int `json:"id"`
    // User defined name of the breakpoint
    Name string `json:"name"`
    // Addr is the address of the breakpoint.
    Addr uint64 `json:"addr"`
    // File is the source file for the breakpoint.
    File string `json:"file"`
    // Line is a line in File for the breakpoint.
    Line int `json:"line"`
    // FunctionName is the name of the function at the current breakpoint, and
    // may not always be available.
    FunctionName string `json:"functionName,omitempty"`

    // Breakpoint condition
    Cond string

    // tracepoint flag
    Tracepoint bool `json:"continue"`
    // retrieve goroutine information
    Goroutine bool `json:"goroutine"`
    // number of stack frames to retrieve
    Stacktrace int `json:"stacktrace"`
    // expressions to evaluate
    Variables []string `json:"variables,omitempty"`
    // LoadArgs requests loading function arguments when the breakpoint is hit
    LoadArgs *LoadConfig
    // LoadLocals requests loading function locals when the breakpoint is hit
    LoadLocals *LoadConfig
    // number of times a breakpoint has been reached in a certain goroutine
    HitCount map[string]uint64 `json:"hitCount"`
    // number of times a breakpoint has been reached
    TotalHitCount uint64 `json:"totalHitCount"`
}
*/

struct Breakpoint
{
    Breakpoint()
        : ID(0),Addr(0),Line(0),Tracepoint(false),Goroutine(false),Stacktrace(0),TotalHitCount(0)
    {
    }
    int ID;
    QString Name;
    quint64 Addr;
    QString File;
    int Line;
    QString FunctionName;
    QString Cond;
    bool Tracepoint;
    bool Goroutine;
    int Stacktrace;
    QStringList Variables;
    LoadConfigPointer pLoadArgs;
    LoadConfigPointer pLoadLocals;
    QMap<QString,quint64> HitCout;
    quint64 TotalHitCount;

    QVariantMap toMap() const
    {
        QVariantMap map;
        map["id"] = ID;
        map["name"] = Name;
        map["addr"] = Addr;
        map["file"] = File;
        map["line"] = Line;
        map["functionName"] = FunctionName;
        map["Cond"] = Cond;
        map["continue"] = Tracepoint;
        map["goroutine"] = Goroutine;
        map["stacktrace"] = Stacktrace;
        map["variables"] = Variables;
        if (pLoadArgs) {
            map["LoadArgs"] = pLoadArgs->toMap();
        } else {
            map["LoadArgs"] = QVariant();
        }
        if (pLoadLocals) {
            map["LoadLocals"] = pLoadLocals->toMap();
        } else {
            map["LoadLocals"] = QVariant();
        }
        QVariantMap m;
        QMapIterator<QString,quint64> ih(HitCout);
        while(ih.hasNext()) {
            ih.next();
            m.insert(ih.key(),ih.value());
        }
        map["hitCout"] = m;
        map["totalHitCount"] = TotalHitCount;
        return map;
    }

    void fromMap(const QVariantMap &map)
    {
        ID = map["id"].toInt();
        Name = map["name"].toString();
        Addr = map["addr"].value<quint64>();
        File = map["file"].toString();
        Line = map["line"].toInt();
        FunctionName = map["functionName"].toString();
        Cond = map["Cond"].toString();
        Tracepoint = map["continue"].toBool();
        Goroutine = map["goroutine"].toBool();
        Stacktrace = map["stacktrace"].toInt();
        Variables = map["variables"].toStringList();

        QVariantMap mla = map["LoadArgs"].toMap();
        if (!mla.isEmpty()) {
            pLoadArgs = LoadConfigPointer(new LoadConfig);
            pLoadArgs->fromMap(mla);
        }
        QVariantMap mll = map["LoadLocals"].toMap();
        if (!mll.isEmpty()) {
            pLoadLocals = LoadConfigPointer(new LoadConfig);
            pLoadLocals->fromMap(mll);
        }
        QVariantMap m = map["hitCout"].toMap();
        QMapIterator<QString,QVariant> im(m);
        while(im.hasNext()) {
            HitCout.insert(im.key(),im.value().value<quint64>());
        }
        TotalHitCount = map["totalHitCount"].value<quint64>();
    }
};
typedef QSharedPointer<Breakpoint> BreakpointPointer;

/*
type Location struct {
    PC       uint64    `json:"pc"`
    File     string    `json:"file"`
    Line     int       `json:"line"`
    Function *Function `json:"function,omitempty"`
}

type Stackframe struct {
    Location
    Locals    []Variable
    Arguments []Variable
}
*/

struct Location
{
    Location() : PC(0), Line(0)
    {
    }
    void fromMap(const QVariantMap &map)
    {
        PC = map["pc"].value<quint64>();
        File = map["file"].toString();
        Line = map["line"].toInt();
        QVariantMap mfn = map["function"].toMap();
        if (!mfn.isEmpty()) {
            pFunction = FunctionPointer(new Function);
            pFunction->fromMap(mfn);
        }
    }
    quint64 PC;
    QString File;
    int Line;
    FunctionPointer pFunction;
};
typedef QSharedPointer<Location> LocationPointer;

struct Stackframe : public Location
{
    void fromMap(const QVariantMap &map)
    {
        Location::fromMap(map);
        foreach (QVariant m, map["Locals"].toList()) {
            Variable v;
            v.fromMap(m.toMap());
            Locals.push_back(v);
        }
        foreach (QVariant m, map["Arguments"].toList()) {
            Variable v;
            v.fromMap(m.toMap());
            Arguments.push_back(v);
        }
    }
    QList<Variable> Locals;
    QList<Variable> Arguments;
};
typedef QSharedPointer<Stackframe> StackframePointer;

/*
type Goroutine struct {
    // ID is a unique identifier for the goroutine.
    ID int `json:"id"`
    // Current location of the goroutine
    CurrentLoc Location `json:"currentLoc"`
    // Current location of the goroutine, excluding calls inside runtime
    UserCurrentLoc Location `json:"userCurrentLoc"`
    // Location of the go instruction that started this goroutine
    GoStatementLoc Location `json:"goStatementLoc"`
    // ID of the associated thread for running goroutines
    ThreadID int `json:"threadID"`
}

// internal G structure.
type Goroutine struct {
    // ID is a unique identifier for the goroutine.
    ID int64 `json:"id"`
    // Current location of the goroutine
    CurrentLoc Location `json:"currentLoc"`
    // Current location of the goroutine, excluding calls inside runtime
    UserCurrentLoc Location `json:"userCurrentLoc"`
    // Location of the go instruction that started this goroutine
    GoStatementLoc Location `json:"goStatementLoc"`
    // Location of the starting function
    StartLoc Location `json:"startLoc"`
    // ID of the associated thread for running goroutines
    ThreadID   int    `json:"threadID"`
    Status     uint64 `json:"status"`
    WaitSince  int64  `json:"waitSince"`
    WaitReason int64  `json:"waitReason"`
    Unreadable string `json:"unreadable"`
    // Goroutine's pprof labels
    Labels map[string]string `json:"labels,omitempty"`
}


// Informations about the current breakpoint
type BreakpointInfo struct {
    Stacktrace []Stackframe `json:"stacktrace,omitempty"`
    Goroutine  *Goroutine   `json:"goroutine,omitempty"`
    Variables  []Variable   `json:"variables,omitempty"`
    Arguments  []Variable   `json:"arguments,omitempty"`
    Locals     []Variable   `json:"locals,omitempty"`
}
*/

struct Goroutine
{
    Goroutine()
        : ID(0), ThreadId(0)
    {
    }

    void fromMap(const QVariantMap &map)
    {
        ID = map["id"].toInt();
        CurrentLoc.fromMap(map["currentLoc"].toMap());
        UserCurrentLoc.fromMap(map["userCurrentLoc"].toMap());
        GoStatementLoc.fromMap(map["goStatementLoc"].toMap());
        StartLoc.fromMap(map["startLoc"].toMap());
        ThreadId = map["threadID"].toInt();
        Status = map["status"].value<quint64>();
        WaitSince = map["waitSince"].value<qint64>();
        WaitReason = map["waitReason"].value<qint64>();
        Unreadable = map["unreadable"].toString();
        QVariantMap m = map["labels"].toMap();
        QMapIterator<QString,QVariant> im(m);
        while(im.hasNext()) {
            Labels.insert(im.key(),im.value().toString());
        }
    }
    int ID;
    Location CurrentLoc;  // Runtime
    Location UserCurrentLoc; // User
    Location GoStatementLoc; // Go
    Location StartLoc; // Start
    int ThreadId;
    quint64 Status;
    qint64 WaitSince;
    qint64 WaitReason;
    QString Unreadable;
    QMap<QString,QString> Labels;
};
typedef QSharedPointer<Goroutine> GoroutinePointer;

inline QString waitReason(int reason) {
    static QString waitReasonStrings[] = {
        "",
        "GC assist marking",
        "IO wait",
        "chan receive (nil chan)",
        "chan send (nil chan)",
        "dumping heap",
        "garbage collection",
        "garbage collection scan",
        "panicwait",
        "select",
        "select (no cases)",
        "GC assist wait",
        "GC sweep wait",
        "GC scavenge wait",
        "chan receive",
        "chan send",
        "finalizer wait",
        "force gc (idle)",
        "semacquire",
        "sleep",
        "sync.Cond.Wait",
        "timer goroutine (idle)",
        "trace reader (blocked)",
        "wait for GC cycle",
        "GC worker (idle)",
        "preempted",
        "debug call",
    };
    if (size_t(reason) < sizeof(waitReasonStrings)/sizeof(waitReasonStrings[0])) {
        return waitReasonStrings[reason];
    }
    return QString("unknown wait reason %1").arg(reason);
}


struct BreakpointInfo
{
    void fromMap(const QVariantMap &map)
    {
        foreach (QVariant m, map["Stacktrace"].toList()) {
            Stackframe v;
            v.fromMap(m.toMap());
            Stacktrace.push_back(v);
        }

        QVariantMap mg = map["goroutine"].toMap();
        if (!mg.isEmpty()) {
            pGoroutine = GoroutinePointer(new Goroutine);
            pGoroutine->fromMap(mg);
        }
        foreach (QVariant m, map["variables"].toList()) {
            Variable v;
            v.fromMap(m.toMap());
            Variables.push_back(v);
        }
        foreach (QVariant m, map["arguments"].toList()) {
            Variable v;
            v.fromMap(m.toMap());
            Arguments.push_back(v);
        }
        foreach (QVariant m, map["locals"].toList()) {
            Variable v;
            v.fromMap(m.toMap());
            Locals.push_back(v);
        }
    }

    QList<Stackframe> Stacktrace;
    GoroutinePointer pGoroutine;
    QList<Variable> Variables;
    QList<Variable> Arguments;
    QList<Variable> Locals;
};
typedef QSharedPointer<BreakpointInfo> BreakpointInfoPointer;

/*
// AsmInstruction represents one assembly instruction at some address
type AsmInstruction struct {
    // Loc is the location of this instruction
    Loc Location
    // Destination of CALL instructions
    DestLoc *Location
    // Text is the formatted representation of the instruction
    Text string
    // Bytes is the instruction as read from memory
    Bytes []byte
    // If Breakpoint is true a breakpoint is set at this instruction
    Breakpoint bool
    // In AtPC is true this is the instruction the current thread is stopped at
    AtPC bool
}
*/
struct AsmInstruction
{
    AsmInstruction()
        : Breakpoint(false),AtPC(false)
    {

    }

    void fromMap(const QVariantMap &map)
    {
        Loc.fromMap(map["Loc"].toMap());
        QVariantMap md = map["destLoc"].toMap();
        if (!md.isEmpty()) {
            pDestLoc = LocationPointer(new Location);
            pDestLoc->fromMap(md);
        }
        Text = map["Text"].toString();
        Bytes = QByteArray::fromBase64(map["Bytes"].toByteArray());
        Breakpoint = map["Breakpoint"].toBool();
        AtPC = map["AtPC"].toBool();
    }

    Location Loc;
    LocationPointer pDestLoc;
    QString Text;
    QByteArray Bytes;
    bool Breakpoint;
    bool AtPC;
};
typedef QSharedPointer<AsmInstruction> AsmInstructionPointer;

/*
type Register struct {
    Name  string
    Value string
}
*/

struct Register
{
    void fromMap(const QVariantMap &map)
    {
        Name = map["Name"].toString();
        Value = map["Value"].toString();
    }

    QString Name;
    QString Value;
};
typedef QSharedPointer<Register> RegisterPointer;


/*
// Thread is a thread within the debugged process.
type Thread struct {
    // ID is a unique identifier for the thread.
    ID int `json:"id"`
    // PC is the current program counter for the thread.
    PC uint64 `json:"pc"`
    // File is the file for the program counter.
    File string `json:"file"`
    // Line is the line number for the program counter.
    Line int `json:"line"`
    // Function is function information at the program counter. May be nil.
    Function *Function `json:"function,omitempty"`

    // ID of the goroutine running on this thread
    GoroutineID int `json:"goroutineID"`

    // Breakpoint this thread is stopped at
    Breakpoint *Breakpoint `json:"breakPoint,omitempty"`
    // Informations requested by the current breakpoint
    BreakpointInfo *BreakpointInfo `json:"breakPointInfo,omitrempty"`
}
*/

struct Thread
{
    Thread() :
        ID(0), PC(0),Line(0),GoroutineID(0)
    {
    }

    void fromMap(const QVariantMap &map)
    {
        ID = map["id"].toInt();
        PC = map["pc"].value<quint64>();
        File = map["file"].toString();
        Line = map["line"].toInt();

        QVariantMap mf = map["function"].toMap();
        if (!mf.isEmpty()) {
            pFunction = FunctionPointer(new Function);
            pFunction->fromMap(mf);
        }
        GoroutineID = map["goroutineID"].toInt();
        QVariantMap mb = map["breakPoint"].toMap();
        if (!mb.isEmpty()) {
            pBreakpoint = BreakpointPointer(new Breakpoint);
            pBreakpoint->fromMap(mb);
        }
        QVariantMap mbi = map["breakPointInfo"].toMap();
        if (!mbi.isEmpty()) {
            pBreakpointInfo = BreakpointInfoPointer(new BreakpointInfo);
            pBreakpointInfo->fromMap(mbi);
        }
    }

    int ID;
    quint64 PC;
    QString File;
    int Line;
    FunctionPointer pFunction;
    int GoroutineID;
    BreakpointPointer pBreakpoint;
    BreakpointInfoPointer pBreakpointInfo;
};
typedef QSharedPointer<Thread> ThreadPointer;

/*
// DebuggerState represents the current context of the debugger.
type DebuggerState struct {
    // CurrentThread is the currently selected debugger thread.
    CurrentThread *Thread `json:"currentThread,omitempty"`
    // SelectedGoroutine is the currently selected goroutine
    SelectedGoroutine *Goroutine `json:"currentGoroutine,omitempty"`
    // List of all the process threads
    Threads []*Thread
    // NextInProgress indicates that a next or step operation was interrupted by another breakpoint
    // or a manual stop and is waiting to complete.
    // While NextInProgress is set further requests for next or step may be rejected.
    // Either execute continue until NextInProgress is false or call CancelNext
    NextInProgress bool
    // Exited indicates whether the debugged process has exited.
    Exited     bool `json:"exited"`
    ExitStatus int  `json:"exitStatus"`
    // When contains a description of the current position in a recording
    When string
    // Filled by RPCClient.Continue, indicates an error
    Err error `json:"-"`
}
*/

struct DebuggerState
{
    DebuggerState() : NextInProgress(false),Exited(false),ExitStatus(0)
    {
    }

    void fromMap(const QVariantMap &map)
    {
        QVariantMap mt = map["currentThread"].toMap();
        if (!mt.isEmpty()) {
            pCurrentThread = ThreadPointer(new Thread);
            pCurrentThread->fromMap(mt);
        }
        QVariantMap mg = map["currentGoroutine"].toMap();
        if (!mg.isEmpty()) {
            pSelectedGoroutine = GoroutinePointer(new Goroutine);
            pSelectedGoroutine->fromMap(mg);
        }
        foreach (QVariant m, map["Threads"].toList()) {
            Thread v;
            v.fromMap(m.toMap());
            Threads.push_back(v);
        }
        NextInProgress = map["NextInProgress"].toBool();
        Exited = map["exited"].toBool();
        ExitStatus = map["exitStatus"].toBool();
        When = map["When"].toString();
    }

    ThreadPointer pCurrentThread;
    GoroutinePointer pSelectedGoroutine;
    QList<Thread> Threads;
    bool NextInProgress;
    bool Exited;
    int ExitStatus;
    QString When;
    QString Err;
};
typedef QSharedPointer<DebuggerState> DebuggerStatePointer;

struct JsonDataIn
{
    virtual void toMap(QVariantMap &map) const = 0;
};

struct JsonDataOut
{
    virtual void fromMap(const QVariantMap &/*map*/) = 0;
};

struct EmptyJsonDataIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &/*map*/) const
    {
    }
};

struct EmptyJsonDataOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap &/*map*/)
    {
    }
};


/*
type DetachIn struct {
    Kill bool
}

type DetachOut struct {
}
*/
struct DetachIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["Kill"] = Kill;
    }
    bool Kill;
};
struct DetachOut : public EmptyJsonDataOut
{
};


/*
type StateIn struct {
}

type StateOut struct {
    State *api.DebuggerState
}
*/

struct StateIn : public EmptyJsonDataIn
{
};

struct StateOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap &map)
    {
        State.fromMap(map["State"].toMap());
    }

    DebuggerState State;
};


/*
type ClearBreakpointIn struct {
    Id   int
    Name string
}

type ClearBreakpointOut struct {
    Breakpoint *api.Breakpoint
}
*/


/*
type ListLocalVarsIn struct {
    Scope api.EvalScope
    Cfg   api.LoadConfig
}

type ListLocalVarsOut struct {
    Variables []api.Variable
}
*/
struct ListLocalVarsIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["Scope"] = Scope.toMap();
        map["Cfg"] = Cfg.toMap();
    }
    EvalScope Scope;
    QString   Expr;
    LoadConfig Cfg;
};

struct ListLocalVarsOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap & map)
    {
        QVariantList all = map["Variables"].toList();
        foreach (QVariant e, all) {
            Variable v;
            v.fromMap(e.toMap());
            Variables.push_back(v);
        }
    }
    QList<Variable> Variables;
};


/*
type EvalIn struct {
    Scope api.EvalScope
    Expr  string
    Cfg   *api.LoadConfig
}

type EvalOut struct {
    Variable *api.Variable
}
*/

struct EvalIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["Scope"] = Scope.toMap();
        map["Expr"] = Expr;
        map["Cfg"] = Cfg.toMap();
    }
    EvalScope Scope;
    QString Expr;
    LoadConfig Cfg;
};

struct EvalOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap &map)
    {
        QVariantMap m = map["Variable"].toMap();
        if (!m.isEmpty()) {
            pVariable = VariablePointer(new Variable);
            pVariable->fromMap(m);
        }
    }
    VariablePointer pVariable;
};


/*
type ListRegistersIn struct {
    ThreadID  int
    IncludeFp bool
}

type ListRegistersOut struct {
    Registers string
    Regs      api.Registers
}
*/

struct ListRegistersIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["ThreadID"] = ThreadID;
        map["IncludeFp"] = IncludeFp;
    }
    int ThreadID;
    bool IncludeFp;
};

struct ListRegistersOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap &map)
    {
        Registers = map["Registers"].toString();
        foreach (QVariant m, map["Regs"].toList()) {
            Register v;
            v.fromMap(m.toMap());
            Regs.push_back(v);
        }
    }
    QString Registers;
    QList<Register> Regs;
};

/*
type ListFunctionArgsIn struct {
    Scope api.EvalScope
    Cfg   api.LoadConfig
}

type ListFunctionArgsOut struct {
    Args []api.Variable
}
*/

struct ListFunctionArgsIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["Scope"] = Scope.toMap();
        map["Cfg"] = Cfg.toMap();
    }
    EvalScope Scope;
    LoadConfig Cfg;
};

struct ListFunctionArgsOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap & map)
    {
        foreach (QVariant e, map["Args"].toList()) {
            Variable v;
            v.fromMap(e.toMap());
            Variables.push_back(v);
        }
    }
    QList<Variable> Variables;
};

/*
type ListGoroutinesIn struct {
}

type ListGoroutinesOut struct {
    Goroutines []*api.Goroutine
}
*/

struct ListGoroutinesIn : public EmptyJsonDataIn
{
};

struct ListGoroutinesOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap & map)
    {
        foreach (QVariant e, map["Goroutines"].toList()) {
            Goroutine v;
            v.fromMap(e.toMap());
            Goroutines.push_back(v);
        }
    }
    QList<Goroutine> Goroutines;
};

/*
type StacktraceIn struct {
    Id    int
    Depth int
    Full  bool
    Cfg   *api.LoadConfig
}

type StacktraceOut struct {
    Locations []api.Stackframe
}
*/
struct StacktraceIn : public EmptyJsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["Id"] = Id;
        map["Depth"] = Depth;
        map["Full"] = Full;
        map["Cfg"] = Cfg.toMap();
    }
    int Id;
    int Depth;
    bool Full;
    LoadConfig Cfg;
};

struct StacktraceOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap & map)
    {
        foreach (QVariant e, map["Locations"].toList()) {
            Stackframe v;
            v.fromMap(e.toMap());
            Locations.push_back(v);
        }
    }
    QList<Stackframe> Locations;
};


enum AssemblyFlavour
{
    GNUFlavour = 0,
    IntelFlavour = 1,
    GoFlavour = 2
};

/*
type DisassembleIn struct {
    Scope          api.EvalScope
    StartPC, EndPC uint64
    Flavour        api.AssemblyFlavour
}

type DisassembleOut struct {
    Disassemble api.AsmInstructions
}
*/
struct DisassembleIn : public JsonDataIn
{
    virtual void toMap(QVariantMap &map) const
    {
        map["Scope"] = Scope.toMap();
        map["StartPC"] = StartPC;
        map["EndPC"] = EndPC;
        map["Flavour"] = Flavour;
    }
    EvalScope Scope;
    quint64 StartPC;
    quint64 EndPC;
    AssemblyFlavour Flavour;
};

struct DisassembleOut : public JsonDataOut
{
    virtual void fromMap(const QVariantMap & map)
    {
        foreach (QVariant e, map["Disassemble"].toList()) {
            AsmInstruction v;
            v.fromMap(e.toMap());
            Disassemble.push_back(v);
        }
    }
    QList<AsmInstruction> Disassemble;
};


#endif // DLVTYPES_H
