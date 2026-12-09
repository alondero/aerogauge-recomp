# Treat direct guest-memory writes as transitional bridges

Status: accepted

Full-course geometry, widescreen HUD adjustment, and save-state restoration currently write directly to guest RDRAM because the original game code and renderer boundary do not yet expose named seams for those behaviors. These bridges are allowed only as measured, ROM-specific transitions; they are not a general port API and are not the model for new features.

The rejected alternative is to expose convenient guest-memory helpers for arbitrary features. That would spread byte-order, address-lifetime, thread-timing, and bounds assumptions across the port. The intended direction is decompiled or named game code, explicit source patches, stable symbols, and versioned mod interfaces. Keeping the current bridges narrow preserves a path toward removing them.
