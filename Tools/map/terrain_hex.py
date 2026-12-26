"""Only skip zero-weight hex samples. Keep derivatives outside divergent control flow."""


def guarded_hex(code, k):
    marker = "float2 st ="
    if code.count(marker) != 1 or "LayerW" in code or "ddy(uv)" not in code.split(marker)[0]:
        raise ValueError("Unexpected or already guarded hex shader")
    # Same channel order as BLEND. W1 can be a float4 or a float2.
    pins = [("LayerW", 0 if k < 4 else 1 if k < 6 else 2)]
    gate = "LayerW." + "xyzwxyxy"[k] + " == 0.0"
    if k == 0:
        # BLEND falls back to grass if the entire weight vector is missing.
        pins += [("OtherW", 1), ("LastW", 2)]
        gate += " && (LayerW.y + LayerW.z + LayerW.w + OtherW.x + OtherW.y + LastW.x + LastW.y >= 1e-3)"
    guard = "[branch] if (" + gate + ") return float3(0,0,0);\n"
    return code.replace(marker, guard + marker, 1), pins
