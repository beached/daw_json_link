# kostya/benchmarks json generator (generate_json.rb), python port
import json, random, string, sys
random.seed(42)
coords = []
for _ in range(524288):
    coords.append({'x': random.random(), 'y': random.random(), 'z': random.random(),
                   'name': ''.join(random.sample(string.ascii_lowercase, 6)) + ' ' + str(random.randrange(10000)),
                   'opts': {'1': [1, True]}})
json.dump({'coordinates': coords, 'info': 'some info'}, open(sys.argv[1], 'w'), indent=2)
