# Spec Delta

## ADDED Requirements

### Requirement: MDEC input and output use DMA channels 0 and 1

The DMA controller SHALL provide channel 0 (MDECin) and channel 1 (MDECout).
Channel 0 SHALL move words from main RAM into the MDEC command/parameter port
in address order. Channel 1 SHALL move decoded words from the MDEC response
port into main RAM. Both channels SHALL honor MADR, BCR, and CHCR addressing
and SHALL complete with the same channel flag and interrupt behavior as the
other channels.

#### Scenario: MDECin feeds the decoder
- **WHEN** channel 0 starts with a block of parameter words
- **THEN** those words reach the decoder in order and the command completes

#### Scenario: MDECout drains the decoder
- **WHEN** channel 1 starts after a decode has produced output
- **THEN** the decoded words are written to main RAM in order and the channel completes

#### Scenario: Completion is observable
- **WHEN** either MDEC channel finishes
- **THEN** its channel flag and the configured interrupt are raised like any other channel
