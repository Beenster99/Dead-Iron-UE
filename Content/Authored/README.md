# Content/Authored (mounted in Unreal as /Game/Authored)

Assets made **by hand in the Unreal editor** live here and are tracked in Git LFS.
Everything else under Content/ is rebuilt by the Tools scripts and is not tracked.

Rules and the full route are in Docs/Authoring.md. In short:
- One folder per area: Lighting/, Niagara/, Physics/, Materials/, Animation/, Levels/ ...
- No Tools script may delete, create or save over anything here (CI: Tools/authored/check_authored.py).
- Commit the .uasset/.umap with the change that uses it, from Si-Beast, on a claude/ branch.
