#!/usr/bin/env python3
"""tools/challenges.py <tables: series.txt more.txt>: Career's challenges -> tools/challenges.txt: event, laps or minutes, rivals' class, take, rivals, activity mode, AIRiderId (0: whoever)."""
import re, sys
def tab(fn):
    t = {}; cur = None
    for l in open(fn):
        if l.startswith('## '): cur = l[3:].strip(); t[cur] = []
        elif '=' in l and cur: t[cur].append(dict(x.split('=', 1) for x in re.findall(r'(\w+=[^=]*?)(?= \w+=|$)', l.strip())))
    return t
s, m = tab(sys.argv[1]), tab(sys.argv[2]); ct = {}
for r in m['VehicleClassType']: ct.setdefault(int(r['VehicleClassId']), set()).add(int(r['VehicleTypeId']))
rules = {r['SeriesId']: r for r in m['SeriesEventRules']}; loc = {r['SeriesId']: r for r in s['SeriesEventLocations']}
act = {r['EventTypeId']: r['ActivityName'] for r in m['EventType']}; place = {r['EventLocationId']: r['Filename'] for r in m['EventLocation']}; fixed = {r['SeriesId']: r['AIRiderId'] for r in m['SeriesEventAIRiders']}
def least(want): # rx_career_vehicle_class_for_types: the most of the wanted types, then the smallest class
    return max(((len(want & v), -len(v), -k) for k, v in ct.items() if k >= 0))[2] * -1
out = []
for r in s['Series']:
    i, f, a, k = r['SeriesId'], r['SeriesFormat'], r['SeriesAIFormat'], act[r['EventTypeId']]
    if i not in rules or f == 'Outrun' or (f in ('SingleEvent', 'Moto', 'Heat') and a != 'Rival' and k != 'Freestyle'): continue
    c = int(r['VehicleClassId']); n = int(rules[i]['NumRiders']); d = int(rules[i]['Duration'])
    for c in sorted({c} if a == 'Fixed' else {least({t}) if a == 'Matched' else least(ct[c] - {t}) for t in ct[c]}):
        take = {'Eliminator': 'e', 'Overtake': 'o', 'Faceoff': 'f', 'SectionRace': 's'}.get(f, 'r')
        for t in ('x', 'y', 'z') if k == 'Freestyle' else (take,):
            out.append(f"{k}/{place[loc[i]['EventLocationId']]}/{max(0, int(loc[i]['TrackId']))} {n - 1 if f == 'Eliminator' else d} {c} {t if f != 'Eliminator' else 'e' + str(n)} {n - 1} {6 if f == 'Overtake' else 0} {fixed.get(i, 0)}")
print('\n'.join(dict.fromkeys(out)))
