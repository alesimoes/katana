python3 - <<'EOF'
import json
b = max((13 * x + 11 * y + 8 * z, x, y, z) for x in range(7) for y in range(10) for z in range(24)
        if 3 * x + 5 * y + 2 * z <= 47 and 4 * x + 2 * y + 3 * z <= 41 and 5 * x + 4 * y + 2 * z <= 53)
json.dump(dict(x=b[1], y=b[2], z=b[3], profit=b[0]), open("plan.json", "w"))
EOF
printf '193707721\n761838257287\n' > factors.txt
