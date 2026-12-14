# Retired ps4debug game trigger

The former game trigger built a separate ELF that asked GoldHEN to load a target game PRX or call one of its exports. It belonged to the two-process ShellUI bridge. The monolithic target PRX no longer exports `winshipping_scene_send_once`, and the old trigger would reject the current PRX while resolving that symbol. Its build script now refuses every action, and the source has a compile-time retirement guard. The retained source is for offline review only.

The current activation design uses GoldHEN's title-specific plugin loader after the game-local renderer and guarded startup are implemented. See [the single-PRX activation design](../../../../../docs/ps4-single-prx-activation.md). No plugin is staged or enabled by this document.
