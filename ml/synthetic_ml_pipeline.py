"""
TrachBreeze - SYNTHETIC data generator + ML model comparison
=============================================================
!!! EVERYTHING PRODUCED BY THIS SCRIPT IS SYNTHETIC (SIMULATED) !!!
!!! It is NOT patient data and NOT sensor data from a real device. !!!

Purpose: validate the preprocessing + ML pipeline (Phase 3-5 of the proposal)
until real data is collected. Every CSV row carries data_source = "SYNTHETIC",
every file name starts with SYNTHETIC_, every figure has a SYNTHETIC watermark.

Run in Google Colab / PyCharm:   python synthetic_ml_pipeline.py
Needs: numpy pandas scikit-learn matplotlib
"""
import os
import numpy as np
import pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from sklearn.ensemble import RandomForestClassifier
from sklearn.svm import SVC
from sklearn.neighbors import KNeighborsClassifier
from sklearn.tree import DecisionTreeClassifier
from sklearn.preprocessing import MinMaxScaler
from sklearn.pipeline import make_pipeline
from sklearn.model_selection import StratifiedKFold, cross_val_score
from sklearn.metrics import (accuracy_score, precision_recall_fscore_support,
                             f1_score, confusion_matrix, ConfusionMatrixDisplay)

OUT = os.environ.get("OUT_DIR", ".")
SEED = 42
rng = np.random.default_rng(SEED)
WATERMARK = "SYNTHETIC DATA - NOT PATIENT DATA"
CLASSES = ["SAFE", "CAUTION", "DANGER"]


# ----------------------------------------------------------------------------
# 1. SYNTHETIC DATA GENERATOR  (7 days, 1 sample / minute)
# ----------------------------------------------------------------------------
def smooth_noise(n, scale, window):
    x = rng.normal(0, 1, n + window)
    k = np.ones(window) / window
    return np.convolve(x, k, mode="valid")[:n] * scale * np.sqrt(window)


def generate(days=7):
    n = days * 24 * 60
    t = np.arange(n)
    hour = (t / 60.0) % 24
    day = t // (24 * 60)

    # --- room climate (Bangladesh winter-like), daily cycle + weather drift ---
    day_offset = rng.normal(0, 2.0, days)[day]                       # cold-wave / warm days
    room_t = 18.5 + day_offset + 4.0 * np.sin(2 * np.pi * (hour - 11) / 24) + smooth_noise(n, 0.35, 30)
    room_h = 62 - 1.8 * (room_t - 20) + smooth_noise(n, 1.2, 40) + rng.normal(0, 0.6, n)

    # --- events: window open (cold+dry), humidifier on (humid), AC/fan (cold) ---
    ev_t = np.zeros(n); ev_h = np.zeros(n); ev_mq = np.zeros(n)
    for _ in range(days * 5):                                        # window open / cold draft
        s = rng.integers(0, n - 120); d = rng.integers(20, 90)
        ev_t[s:s + d] -= rng.uniform(2.5, 6.0); ev_h[s:s + d] -= rng.uniform(5, 18)
    for _ in range(days * 2):                                        # humidifier on
        s = rng.integers(0, n - 200); d = rng.integers(40, 160)
        ev_h[s:s + d] += rng.uniform(8, 16)
    for _ in range(days * 4):                                        # cooking / mosquito coil / traffic smoke
        s = rng.integers(0, n - 100); d = rng.integers(10, 70)
        ev_mq[s:s + d] += rng.uniform(80, 330)
    room_t_f = room_t + ev_t
    room_h_f = np.clip(room_h + ev_h, 15, 95)

    # --- stoma-level microclimate: warmer & more humid than room, lagged ---
    stoma_t = 27 + 0.45 * (room_t_f - 20) + 1.0 * np.sin(2 * np.pi * (hour - 3) / 24) + smooth_noise(n, 0.15, 10)
    stoma_h = 45 + 0.55 * (room_h_f - 50) + smooth_noise(n, 0.8, 8) + rng.normal(0, 0.8, n)
    stoma_t = np.clip(stoma_t, 12, 38); stoma_h = np.clip(stoma_h, 15, 98)

    # --- MQ-135 raw ADC (after 2/3 divider scale), evening bump + events ---
    mq = 300 + 40 * np.sin(2 * np.pi * (hour - 6) / 24) + ev_mq + smooth_noise(n, 12, 20) + rng.normal(0, 6, n)
    mq = np.clip(mq, 100, 1500)

    # --- sensor noise (SHT21 ~ +/-0.3C, DHT22 ~ +/-0.5C) ---
    df = pd.DataFrame({
        "minute": t,
        "hour_of_day": hour.round(2),
        "sht21_temp": stoma_t + rng.normal(0, 0.15, n),
        "sht21_hum": stoma_h + rng.normal(0, 0.8, n),
        "dht22_temp": room_t_f + rng.normal(0, 0.25, n),
        "dht22_hum": room_h_f + rng.normal(0, 1.0, n),
        "mq135_raw": mq.round().astype(int),
    })

    # --- latent "airway risk" (stands in for the patient-diary ground truth) ---
    # depends on cold stoma air, dry air, pollution AND on the 10-min trend (falling humidity).
    sens = rng.normal(1.0, 0.15, days)[day]                          # patient sensitivity varies by day
    hum_trend = pd.Series(df.sht21_hum).diff(10).fillna(0).values
    risk = (np.clip((24 - df.sht21_temp.values) / 6, 0, 2) * 1.0
            + np.clip((46 - df.sht21_hum.values) / 15, 0, 2) * 1.1
            + np.clip((df.mq135_raw.values - 380) / 250, 0, 2) * 0.9
            + np.clip(-hum_trend / 6, 0, 1.5) * 0.8) * sens
    risk += smooth_noise(n, 0.08, 30)                                # diary is subjective
    label = np.where(risk >= 0.95, 2, np.where(risk >= 0.45, 1, 0))
    # diary noise: ~8% of labels slip to a neighbouring class
    flip = rng.random(n) < 0.08
    label = np.where(flip, np.clip(label + rng.choice([-1, 1], n), 0, 2), label)
    df["risk_label"] = label
    df["data_source"] = "SYNTHETIC"
    return df


# ----------------------------------------------------------------------------
# 2. FEATURE ENGINEERING (same features as the firmware / proposal)
# ----------------------------------------------------------------------------
def add_features(df):
    d = df.copy()
    d["temp_delta"] = d.dht22_temp - d.sht21_temp
    d["hum_delta"] = d.dht22_hum - d.sht21_hum
    for c in ["sht21_temp", "sht21_hum", "mq135_raw"]:
        d[c + "_avg10"] = d[c].rolling(10, min_periods=1).mean()
    d["hum_slope10"] = d.sht21_hum.diff(10).fillna(0)
    d["temp_slope10"] = d.sht21_temp.diff(10).fillna(0)
    return d


FEATURES = ["sht21_temp", "sht21_hum", "dht22_temp", "dht22_hum", "mq135_raw",
            "temp_delta", "hum_delta", "sht21_temp_avg10", "sht21_hum_avg10",
            "mq135_raw_avg10", "hum_slope10", "temp_slope10"]


def watermark(fig):
    # small, unobtrusive footer note only (no large overlay on the plots)
    fig.text(0.99, 0.008, "simulated data", ha="right", fontsize=7, color="gray")


def threshold_rule(X):
    """Firmware baseline: same fixed thresholds as main.cpp (stoma temp / hum / MQ)."""
    t, h, m = X["sht21_temp"].values, X["sht21_hum"].values, X["mq135_raw"].values
    cold = np.where(t < 20, 2, np.where(t < 22, 1, 0))
    dry = np.where(h < 35, 2, np.where(h < 40, 1, 0))
    air = np.where(m > 500, 2, np.where(m > 400, 1, 0))
    return np.maximum(np.maximum(cold, dry), air)


def main():
    df = add_features(generate())
    csv_path = os.path.join(OUT, "SYNTHETIC_trach_data.csv")
    df.to_csv(csv_path, index=False)
    print(f"[SYNTHETIC] saved {csv_path}  rows={len(df)}")
    print("[SYNTHETIC] class share:", df.risk_label.value_counts(normalize=True).sort_index().round(3).to_dict())

    # --- Fig 1: time series (2 days) ---
    sub = df[df.minute < 2 * 24 * 60]
    fig, ax = plt.subplots(4, 1, figsize=(11, 9), sharex=True)
    x = sub.minute / 60
    ax[0].plot(x, sub.sht21_temp, label="Stoma T (SHT21)"); ax[0].plot(x, sub.dht22_temp, label="Room T (DHT22)")
    ax[0].set_ylabel("Temp (C)"); ax[0].legend(loc="upper right")
    ax[1].plot(x, sub.sht21_hum, label="Stoma RH"); ax[1].plot(x, sub.dht22_hum, label="Room RH")
    ax[1].set_ylabel("RH (%)"); ax[1].legend(loc="upper right")
    ax[2].plot(x, sub.mq135_raw, color="purple"); ax[2].set_ylabel("MQ-135 raw")
    ax[3].fill_between(x, sub.risk_label, step="mid", color="crimson", alpha=0.6)
    ax[3].set_ylabel("Risk label"); ax[3].set_yticks([0, 1, 2]); ax[3].set_yticklabels(CLASSES); ax[3].set_xlabel("Hours")
    fig.suptitle("Sensor stream (2 of 7 days)")
    watermark(fig); fig.tight_layout(); fig.savefig(os.path.join(OUT, "SYNTHETIC_fig1_sensor_stream.png"), dpi=130); plt.close(fig)

    # --- temporal split 70/15/15 (as in the proposal) ---
    n = len(df); i1, i2 = int(n * 0.70), int(n * 0.85)
    tr, va, te = df.iloc[:i1], df.iloc[i1:i2], df.iloc[i2:]
    Xtr, ytr, Xva, yva, Xte, yte = tr[FEATURES], tr.risk_label, va[FEATURES], va.risk_label, te[FEATURES], te.risk_label

    models = {
        "Random Forest": make_pipeline(MinMaxScaler(), RandomForestClassifier(n_estimators=40, max_depth=8, class_weight="balanced", random_state=SEED, n_jobs=-1)),
        "SVM (RBF)": make_pipeline(MinMaxScaler(), SVC(kernel="rbf", C=3, gamma="scale", class_weight="balanced", random_state=SEED)),
        "KNN (k=5)": make_pipeline(MinMaxScaler(), KNeighborsClassifier(n_neighbors=5)),
        "Decision Tree": make_pipeline(MinMaxScaler(), DecisionTreeClassifier(max_depth=8, class_weight="balanced", random_state=SEED)),
    }
    cv = StratifiedKFold(5, shuffle=True, random_state=SEED)
    rows, preds = [], {}
    for name, m in models.items():
        cvs = cross_val_score(m, pd.concat([Xtr, Xva]), pd.concat([ytr, yva]), cv=cv, scoring="f1_weighted").mean()
        m.fit(Xtr, ytr)
        p = m.predict(Xte); preds[name] = p
        pr, rc, f1, _ = precision_recall_fscore_support(yte, p, average="weighted", zero_division=0)
        rec_per = precision_recall_fscore_support(yte, p, labels=[0, 1, 2], zero_division=0)[1]
        rows.append(dict(model=name, accuracy=accuracy_score(yte, p), precision_w=pr, recall_w=rc, f1_weighted=f1,
                         f1_macro=f1_score(yte, p, average="macro"), danger_recall=rec_per[2],
                         cv5_f1_weighted=cvs))
    # baseline
    pb = threshold_rule(Xte); preds["Threshold rule (baseline)"] = pb
    pr, rc, f1, _ = precision_recall_fscore_support(yte, pb, average="weighted", zero_division=0)
    rec_per = precision_recall_fscore_support(yte, pb, labels=[0, 1, 2], zero_division=0)[1]
    rows.append(dict(model="Threshold rule (baseline)", accuracy=accuracy_score(yte, pb), precision_w=pr, recall_w=rc,
                     f1_weighted=f1, f1_macro=f1_score(yte, pb, average="macro"), danger_recall=rec_per[2], cv5_f1_weighted=np.nan))
    res = pd.DataFrame(rows).round(3)
    res.insert(0, "data_source", "SYNTHETIC")
    res.to_csv(os.path.join(OUT, "SYNTHETIC_model_comparison.csv"), index=False)
    print("\n=== SYNTHETIC-DATA model comparison (temporal test set, last 15%) ===")
    print(res.drop(columns="data_source").to_string(index=False))

    best = res[res.model != "Threshold rule (baseline)"].sort_values("f1_macro", ascending=False).iloc[0].model  # macro-F1: fair under class imbalance
    print("\nBest model on SYNTHETIC data:", best)

    # --- Fig 2: comparison bars ---
    fig, ax = plt.subplots(figsize=(10, 5))
    w = 0.25; idx = np.arange(len(res))
    ax.bar(idx - w, res.accuracy, w, label="Accuracy"); ax.bar(idx, res.f1_weighted, w, label="F1 (weighted)")
    ax.bar(idx + w, res.danger_recall, w, label="DANGER recall")
    ax.set_xticks(idx); ax.set_xticklabels(res.model, rotation=15); ax.set_ylim(0, 1.05); ax.legend(loc="lower right")
    ax.set_title("Model comparison (temporal test set)")
    watermark(fig); fig.tight_layout(); fig.savefig(os.path.join(OUT, "SYNTHETIC_fig2_model_comparison.png"), dpi=130); plt.close(fig)

    # --- Fig 3: confusion matrices (best ML + baseline) ---
    fig, ax = plt.subplots(1, 2, figsize=(11, 4.6))
    for a, nm in zip(ax, [best, "Threshold rule (baseline)"]):
        ConfusionMatrixDisplay(confusion_matrix(yte, preds[nm], labels=[0, 1, 2]), display_labels=CLASSES).plot(ax=a, colorbar=False, cmap="Blues")
        a.set_title(nm)
    fig.suptitle("Confusion matrices")
    watermark(fig); fig.tight_layout(); fig.savefig(os.path.join(OUT, "SYNTHETIC_fig3_confusion.png"), dpi=130); plt.close(fig)

    # --- Fig 4: RF feature importance ---
    rf = models["Random Forest"].named_steps["randomforestclassifier"]
    imp = pd.Series(rf.feature_importances_, index=FEATURES).sort_values()
    fig, ax = plt.subplots(figsize=(8, 5)); imp.plot.barh(ax=ax, color="teal")
    ax.set_title("Random Forest feature importance")
    watermark(fig); fig.tight_layout(); fig.savefig(os.path.join(OUT, "SYNTHETIC_fig4_feature_importance.png"), dpi=130); plt.close(fig)

    # --- embedded size hint ---
    nodes = sum(e.tree_.node_count for e in rf.estimators_)
    print(f"\nRF size: {len(rf.estimators_)} trees, {nodes} nodes total (fits ESP32 easily)")
    print("\nREMINDER: all numbers above come from SIMULATED data. They validate the pipeline,")
    print("they are NOT evidence of real-world accuracy.")


if __name__ == "__main__":
    main()
