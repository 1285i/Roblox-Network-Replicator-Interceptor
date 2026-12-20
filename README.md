# Roblox-Network-Replicator-Interceptor

-

## Infomation
** Main Objects **
`Network::Client` | the network object for your game
`MegaReplicator` | hub of network code, not a game object
`Network::Replicator` | base class for objects in the MegaReplicator's `Replicator` list, this holds fields and functions other classes share
`Network::ClientReplicator` | the client version of `Replicator`, the same queue fields as `Replicator`. It changes the read slots for incoming events
** Event Object **
`Event entry` | slot in the event table, stores an index which points to a descriptor, | `MegaReplicator+mega_event_table`
`Reflection::EventDesc` descriptor | a record with 3 text strings: event name, class name and catergory such as `AncestryChanged`, `Instance`, and `Signals` | `entry+event_entry_descriptor`
`EventInvocationItem` | this is 1 outbound event for 1 Replicator. It holds the target, event entry, event args, queue time, common ID, and a pointer to the Replicator
`SharedEventInvocationItem` | 1 outbound event in a shared queue. It holds the target, event object, args vector, event entry and common ID | `MegaReplicator+mega_shared0` or `MegaReplicator+mega_shared1`
`DeserializedEventInvocationItem` | 1 inbound event decoded from the data that the server sent. It holds the target, event descriptor (`Reflection::EventDescriptor`), args vector, time, and type 7 | created by the type 7 deserializer
`Instance` | a game object such as a part. The event of the item is an `Instance` | pointer at `descriptor+instance_class`. name text is at `*(Instance+instance_name)`
`RemoteEvent`, `RemoteFunction`, `UnreliableRemoteEvent` | game object classes for remote calls, has its own hander at vtable
