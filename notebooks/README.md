# notebooks

Model exploration, split by what the model detects. Reusable code sits in `.py` files next to the notebooks.

## `fall/`: fall detection

| Folder | What | Status |
|---|---|---|
| `fall model/` | First fall work: dataset choice, FallAllD forest, WEDA-FALL test, gyro unit, export to C (`fad_utils.py`, `export_models_to_c.py`) | The base everything below imports |
| `falling-DL/` | The watch pipeline re-tested by person (Stages 1–5), simulator `pipeline.py`, accel-only forest export | Gave today's watch pipeline |
| `testing for gyro/` | Does the gyro help? FallAllD + WEDA-FALL merged and split by person; `gyro_common.py` (shared by the next two) | Done: stay accel-only |
| `fall physics features/` | Descent / impact / stillness features, confirmation and stacked models, confirmatory test, C export of the upgraded pipeline | Done; P4 + score runs in shadow mode on the watch |
| `fall gridsearch/` | XGBoost settings search | Done: no setting adopted |
| `update_since_wed_4nov.ipynb` | Plain-words summary of the early fall work | Reference |

## `adl/`: activities of daily living (still / moving, activity levels)

| Folder | What | Status |
|---|---|---|
| `Model based of UCI DataSet/` | First still/moving forest (UCI HAR), Capture-24 and HAR70+ tests | Its forest still runs on the watch |
| `Developing stronger movement classifier/` | Richer-feature experiments (Capture-24, GOTOV) | Failed the pre-set test |
| `still-moving-DL/` | Activity model v2 (XGBoost + HMM, 4 levels), axis alignment, C export. **Holds `.venv-tf`, the GPU Python environment the fall notebooks use too** | On the watch |

## Running

- **Light work** (loading data, plots): any Python with numpy / pandas, e.g. anaconda.
- **Training (GPU only):** `adl/still-moving-DL/.venv-tf/Scripts/python.exe` (XGBoost and PyTorch with CUDA on the RTX 3060).
  From a fall folder that's `..\..\adl\still-moving-DL\.venv-tf\Scripts\python.exe`.
- Data lives in `data/` at the repo root (git-ignored), reached as `../../../data` from any folder here.
