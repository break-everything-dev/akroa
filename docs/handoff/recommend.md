# Handoff: `modules/recommend`

Work in progress — this note is updated as each part lands.

Done and tested: `Features`, `Candidate`, `ListeningRecord`, `TasteProfile`,
`TasteProfileBuilder` (value types, taste learning, JSON round trip).

In progress: `ContentBasedRecommender`, `SeriesNavigator`,
`AutoDownloadPlanner`, `CompositeRecommender` + `Scorer` seam, evaluation
helper, catalogue query suggestions.

Build: `cmake -S . -B build/agent-recommend -G Ninja -DDOGEAR_MODULES="recommend"`.
