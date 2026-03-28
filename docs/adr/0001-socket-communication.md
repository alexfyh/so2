# ADR-0001: Use of TCP Sockets for Inter-Node Communication

## Status
Accepted

## Context
The EOP v0.1 milestone requires implementing a communication layer between nodes in a distributed system.

The system must:
- Support multiple concurrent clients
- Provide low-level control over connections
- Allow custom protocol design
- Ensure high performance and minimal overhead

According to the project constraints, no high-level RPC frameworks are allowed in v0.1.

## Decision
We will use TCP sockets implemented in C/C++ using POSIX/BSD socket APIs.

This includes:
- socket()
- bind()
- listen()
- accept()
- recv()
- send()

## Consequences

### Positive
- Full control over communication
- High performance
- Deep understanding of networking fundamentals

### Negative
- Increased implementation complexity
- Manual handling of concurrency and message framing
- Higher risk of bugs if not carefully implemented

## Alternatives Considered
- gRPC → rejected (too abstract, hides transport layer)
- HTTP REST → rejected (not suitable for low-level control)
- ZeroMQ → rejected (adds abstraction not allowed in v0.1)
