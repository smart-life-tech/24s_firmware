# 24S SmartHub Black Box — Capacity and Power-Interruption Validation

## Implemented storage layout

- Flash partition label: `black_box`.
- Reserved partition size: 512 KiB.
- Metadata: two 4 KiB alternating header sectors.
- Record area: eight 4 KiB sectors.
- Record size: 64 bytes.
- Logical ring capacity: 500 records.
- Record contents: timestamp, event type, pack voltage, pack current, event auxiliary value, 24 cell-voltage fields and average temperature.
- Metadata checkpoints: periodically, every eight appended records, and at sector/capacity boundaries.

The firmware treats this log as diagnostic history. Cell protection, the comparator hardware shutdown and output inhibition do not depend on successful Black Box writes.

## Expected behavior

1. New events are appended to the record ring.
2. When the 500-record capacity is reached, the write pointer wraps and the oldest sector is reused.
3. Metadata is journaled in two alternating header slots. After selecting the newest valid header at boot, the next header write targets the alternate slot so a partially written update leaves the previous valid header available.
4. If MQTT upload succeeds and no new records arrive during the upload snapshot, the logical buffer is cleared by committing an empty header. An incomplete upload retains the buffered records.
5. Because metadata checkpoints are periodic, entries appended after the last valid checkpoint may not appear after abrupt power removal. During capacity rollover, the destination sector is erased before reuse; interruption during that erase can affect older records in the sector being reclaimed while the previous header still references the full ring. The log is diagnostic storage and is not power-fail-atomic. This is not a protection-system behavior.

## Prototype acceptance procedure

Run these checks on an assembled board with a known-good flash device and a controllable power supply. Save serial logs and the uploaded/decoded event records with the test results.

### Capacity and rollover

1. Start with an empty Black Box partition and record the reported count.
2. Generate at least 600 uniquely identifiable test events.
3. Confirm the logical count saturates at 500 and does not exceed the configured capacity.
4. Confirm retained records remain in chronological order after rollover and that the newest 500 events are recoverable.
5. Repeat through at least two complete ring rotations.

### Power interruption

1. Remove power after 1, 7, 8, 9, 63, 64 and 65 newly appended test records.
2. Repeat while the ring is at capacity and the write pointer is approaching a sector boundary.
3. Repeat during sector reuse and during metadata checkpoint activity.
4. Reapply power and verify the header is readable, the output remains in its boot-safe OFF state, and recovered event ordering/counts are internally consistent.
5. During the rollover/sector-reuse case, identify any records lost or corrupted in the sector being reclaimed. Confirm that the software log reports or tolerates this diagnostic-data limitation without affecting the independent cell, current, temperature or hardware comparator protection paths.

### Upload behavior

1. Upload a known set of stored events to the configured MQTT broker and verify payload order and event fields.
2. Interrupt connectivity partway through upload; confirm the buffer is retained.
3. Complete upload without concurrent writes; confirm the logical buffer is cleared.
4. Add new records during an upload snapshot; confirm the newer records are not cleared with the older snapshot.

This document defines the behavior and acceptance procedure. It is not a claim that physical capacity, rollover or power-interruption testing has already been performed.
