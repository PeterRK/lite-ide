[![Build Status](https://drone.io/bitbucket.org/devonit/qjsonrpc/status.png)](https://drone.io/bitbucket.org/devonit/qjsonrpc/latest)

Overview
=======

QJsonRpc is a Qt implementation of the JSON-RPC protocol.
It integrates nicely with Qt, leveraging Qt's meta object system in order
to provide services over the JSON-RPC protocol. QJsonRpc is licensed under
the LGPLv2.1.

- [JSON](http://www.json.org/) is a lightweight data interchange format.
- [JSON-RPC](http://jsonrpc.org/) is lightweight remote procedure call protocol similar to XML-RPC.

Help / Questions / Suggestions
============
[qjsonrpc-development](http://groups.google.com/group/qjsonrpc-development)

Requirements
============

- Qt 6 for the vendored copy in LiteIDE

Features
========

- Support for JSON-RPC 2.0
- Easily create services using the Qt meta object system

Building the vendored copy
==========================

LiteIDE uses QJsonRpcSocket to exchange messages over the TCP connection to Delve.
Build the static library from the LiteIDE repository root.

    cmake -S . -B build/cmake -G Ninja
    cmake --build build/cmake --target qjsonrpc
