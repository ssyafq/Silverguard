"""Stage 2 fall models other than the watch's forest, trained on the GPU only (XGBoost, a small 1D CNN).

Every model is a "recipe" with the same two calls, on raw windows (accel in g, (n, 125, 3)):
    m = Recipe(seed).fit(acc, y)        # trained on windows that passed the 2.5 g trigger
    s = m.score(acc)                    # higher = more like a fall, any scale
so the same object scores the cross-validation windows AND runs inside pipeline.candidates().

Accelerometer only: the decision from Stages 2-3 (the gyro added nothing once the whole pipeline ran).
Settings are fixed here, before any result is seen, and are not tuned on FallAllD's test people.
"""
import os

os.environ.setdefault('KERAS_BACKEND', 'torch')        # must be set before Keras is imported

import numpy as np
from sklearn.model_selection import GroupKFold

import common as c

fu, ex = c.fu, c.ex
ACCEL_FEATURES = ['am_mean', 'am_std', 'am_min', 'am_max', 'am_range', 'am_jerk_max', 'am_energy', 'am_tail_std']


def require_gpu():
    """GPU only (the laptop overheated training on the CPU). Stop instead of falling back."""
    import torch
    assert torch.cuda.is_available(), 'no GPU visible to PyTorch: stopping (no CPU training)'
    torch.backends.cudnn.allow_tf32 = False             # full 32-bit maths, as in still-moving-DL
    torch.backends.cuda.matmul.allow_tf32 = False
    return torch.cuda.get_device_name(0)


def accel_features(acc):
    """The watch's 8 accel-magnitude features (fad_utils.make_features; gyro columns unused)."""
    zeros = np.zeros_like(acc)
    return fu.make_features(acc, zeros)[ACCEL_FEATURES].to_numpy(np.float32)


class XGB:
    """Gradient-boosted trees on the 8 features. 200 trees of depth 4: small enough for the ESP32 as C."""
    PARAMS = dict(n_estimators=200, max_depth=4, learning_rate=0.1, subsample=0.8, colsample_bytree=0.8,
                  min_child_weight=1, tree_method='hist', device='cuda', eval_metric='logloss')

    def __init__(self, seed=c.SEED):
        self.seed = seed

    def fit(self, acc, y):
        import xgboost as xgb
        X = accel_features(acc)
        spw = (y == 0).sum() / max((y == 1).sum(), 1)              # balance falls vs not, like the forest
        self.m = xgb.XGBClassifier(**self.PARAMS, scale_pos_weight=spw, random_state=self.seed).fit(X, y)
        return self

    def score(self, acc):
        return self.m.predict_proba(accel_features(acc))[:, 1]

    def size(self):
        nodes = self.m.get_booster().trees_to_dataframe().shape[0]
        return f'{self.PARAMS["n_estimators"]} trees, {nodes} nodes'


class SVM:
    """Baseline (CPU; user approved, 2 threads): RBF support vector machine on the 8 features, scaled first.
    Score = distance from the boundary (decision_function). Fixed: C=1, gamma='scale', balanced classes."""

    def __init__(self, seed=c.SEED):
        self.seed = seed

    def fit(self, acc, y):
        from sklearn.pipeline import make_pipeline
        from sklearn.preprocessing import StandardScaler
        from sklearn.svm import SVC
        self.m = make_pipeline(StandardScaler(), SVC(kernel='rbf', C=1.0, gamma='scale', class_weight='balanced',
                                                     random_state=self.seed)).fit(accel_features(acc), y)
        return self

    def score(self, acc):
        return self.m.decision_function(accel_features(acc))

    def size(self):
        n = int(self.m[-1].n_support_.sum())
        return f'{n:,} support vectors x {len(ACCEL_FEATURES)} features (~{n * len(ACCEL_FEATURES) * 4 / 1024:.0f} kB as float32)'


class CNN:
    """A small 1D CNN on the 2.5 s of |a| (orientation-free, like the features). About 7k weights."""
    EPOCHS, BATCH, LR = 40, 128, 1e-3

    def __init__(self, seed=c.SEED):
        self.seed = seed

    @staticmethod
    def _input(acc):
        return ((np.linalg.norm(acc, axis=2) - 1.0) / 2.0)[..., None].astype(np.float32)   # 1 g at rest -> 0

    @staticmethod
    def build():
        import keras
        L = keras.layers

        def block(x, f, w, pool=True):
            x = L.Conv1D(f, w, padding='same', use_bias=False)(x)
            x = L.ReLU()(L.BatchNormalization()(x))
            return L.MaxPooling1D(2)(x) if pool else x
        inp = keras.Input((fu.WIN, 1))
        x = block(inp, 16, 7)
        x = block(x, 32, 5)
        x = block(x, 32, 3, pool=False)
        x = L.Concatenate()([L.GlobalAveragePooling1D()(x), L.GlobalMaxPooling1D()(x)])  # max: where the spike is
        x = L.Dropout(0.2)(L.Dense(16, activation='relu')(x))
        return keras.Model(inp, L.Dense(1, activation='sigmoid')(x), name='fall_cnn')

    def fit(self, acc, y):
        import keras
        keras.utils.set_random_seed(self.seed)
        self.m = self.build()
        assert self.m.weights[0].value.device.type == 'cuda', 'CNN is not on the GPU'
        self.m.compile(optimizer=keras.optimizers.Adam(self.LR), loss='binary_crossentropy')
        w = {0: len(y) / (2 * (y == 0).sum()), 1: len(y) / (2 * (y == 1).sum())}       # balanced
        self.m.fit(self._input(acc), y.astype(np.float32), epochs=self.EPOCHS, batch_size=self.BATCH,
                   class_weight=w, shuffle=True, verbose=0)
        return self

    def score(self, acc):
        return self.m.predict(self._input(acc), batch_size=1024, verbose=0)[:, 0]

    def size(self):
        return f'{self.m.count_params():,} weights'


def pick_threshold(Recipe, acc, y, groups, seed):
    """The watch's rule for any model: 5-fold grouped CV on these (training) people's triggered windows,
    then the strictest score threshold that keeps 90% recall of ALL their fall windows (trigger misses included)."""
    trig = np.linalg.norm(acc, axis=2).max(1) > ex.TRIGGER_G
    A, ys, gs = acc[trig], y[trig], groups[trig]
    s = np.zeros(len(ys))
    for k, (a, b) in enumerate(GroupKFold(5).split(A, ys, gs)):
        s[b] = Recipe(seed + 1 + k).fit(A[a], ys[a]).score(A[b])
    need = min(ex.MIN_RECALL * y.sum() / ys.sum(), 1.0)
    for t in np.unique(s)[::-1]:
        if (s[ys == 1] >= t).mean() >= need:
            return float(t)
    return float(s.min())


def train(Recipe, acc, y, groups, seed):
    """Threshold from inner CV, then the model on all these people's triggered windows -> pipeline model dict."""
    thr = pick_threshold(Recipe, acc, y, groups, seed)
    trig = np.linalg.norm(acc, axis=2).max(1) > ex.TRIGGER_G
    m = Recipe(seed).fit(acc[trig], y[trig])
    return {'score': m.score, 'thr': thr, 'model': m}
