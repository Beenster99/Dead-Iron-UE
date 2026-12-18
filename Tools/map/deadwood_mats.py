"""The dead wood models' materials (Tools/map/deadwood_models.py, Tools/map/ue_foliage.py place_deadwood): plain
Python, no numpy, so the Unreal editor's Python can read it. rgb is linear."""
MATS = {
    "Bark": {"name": "DeadWood_Bark", "rgb": [0.105, 0.085, 0.068], "rough": 0.92},
    "BarkGrey": {"name": "DeadWood_BarkGrey", "rgb": [0.20, 0.19, 0.17], "rough": 0.9},
    "Cut": {"name": "DeadWood_Cut", "rgb": [0.30, 0.235, 0.155], "rough": 0.85},
    "CutOld": {"name": "DeadWood_CutOld", "rgb": [0.25, 0.22, 0.17], "rough": 0.9},
    "Bleached": {"name": "DeadWood_Bleached", "rgb": [0.46, 0.43, 0.37], "rough": 0.8},
    "Soil": {"name": "DeadWood_Soil", "rgb": [0.095, 0.072, 0.05], "rough": 0.97},
    "Turf": {"name": "DeadWood_Turf", "rgb": [0.065, 0.075, 0.035], "rough": 0.96},
    "Stone": {"name": "DeadWood_Stone", "rgb": [0.085, 0.08, 0.07], "rough": 0.9},
    "Moss": {"name": "DeadWood_Moss", "rgb": [0.10, 0.16, 0.04], "rough": 0.95},
}

