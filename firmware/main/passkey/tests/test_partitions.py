import csv
from pathlib import Path
root = Path(__file__).resolve().parents[3]
def read(name):
    with (root / name).open() as fp:
        return {r[0].strip(): [v.strip() for v in r[1:]]
                for r in csv.reader(line for line in fp if line.strip() and not line.startswith("#"))}
def size(s):
    return int(s[:-1])*1024*1024 if s.endswith("M") else int(s,0)
base=read("partitions_muse.csv")
opt=read("partitions_muse_s318_passkey.csv")
assert all(opt[k]==v for k,v in base.items())
assert set(opt)-set(base)=={"fido_nvs"}
assert opt["fido_nvs"][:4]==["data","nvs","0x822000","0xD000"]
ranges=sorted((int(v[2],0),int(v[2],0)+size(v[3]),k) for k,v in opt.items())
assert all(a[1]<=b[0] for a,b in zip(ranges,ranges[1:]))
assert ranges[-1][1]==16*1024*1024
print("partition geometry OK")
