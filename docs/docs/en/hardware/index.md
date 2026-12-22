# Breadboard Hardware Reference

These pages support the three-board breadboard build. Read the inventory and
construction basics, then follow the phased
[implementation plan](../implementation/index.md). Consult the other pages when
a phase refers to them; their order is not the chip-installation order.

| Page | Purpose |
| --- | --- |
| [Inventory](inventory.md) | Parts, passive components, power distribution, and required bench equipment |
| [Pin mapping](pin-mapping.md) | Authoritative IC pin maps, signal ownership, and logic-domain checks |
| [Construction](construction.md) | Breadboard topology, socket placement, and jumper routing |
| [Output buffer](output-buffer.md) | AHCT244 channel allocation and enable behavior |
| [Bus isolation](bus-isolation.md) | Data transceiver operating modes and address ownership |

See [SRAM loading and bank switching](address-interface.md) for the memory
design. Use the [RIGOL DHO814 capture plan](oscilloscope.md) for analogue
integrity and exact timing, and the
[DSLogic Plus capture plan](logic-analyzer.md) for bus-wide digital state and
event ordering. Individual implementation pass gates name the captures
required at each phase.
