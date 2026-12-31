# The add-on interface

[blenderborn_addon.h](blenderborn_addon.h) is plain C, and explains itself. The guide to it is [docs/ADDONS.md](../../../docs/ADDONS.md). New functions are only added at the end, so add-ons built today keep working. Before calling something added after version 1, check that `api->size` reaches it.
