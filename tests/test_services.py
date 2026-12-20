import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"services"))
from schema import decode, record, telemetry, line_protocol
from ingest import Outbox

def fixture():
    # Explicitly synthetic unit-test fixture; never published or stored as live data.
    return dict(device_id="spark01",boot_id="0123456789abcdef",sequence=1,uptime_ms=1000,
                sample_ms=950,valid=15,motion_events=0,sensor_cycles=4,heap_min_bytes=10000,
                control_late_ms=0,command_drops=0,publish_errors=0,temperature_c=25.1,
                humidity_pct=50.2,light_lux=15.0,proximity=0,accel_x_g=0,accel_y_g=0,
                accel_z_g=1,gyro_x_dps=0,gyro_y_dps=0,gyro_z_dps=0,motion=False,
                output_on=False,local_lock=False)

class SchemaTests(unittest.TestCase):
    def test_valid_sample(self):
        tags,fields=telemetry(fixture(),"spark01")
        line=line_protocol("bench_telemetry",tags,fields,123456789)
        self.assertIn("temperature_c=25.1",line)
        self.assertIn("sequence=1i",line)
        self.assertTrue(line.endswith(" 123456789"))

    def test_missing_sensor_is_omitted_not_zero(self):
        obj=fixture();obj.update(valid=14,temperature_c=None,humidity_pct=None)
        _,fields=telemetry(obj,"spark01")
        self.assertNotIn("temperature_c",fields)

    def test_reject_corrupt_data(self):
        for key,value in [("temperature_c",True),("humidity_pct",101),("accel_z_g",float("nan")),
                          ("sequence",-1),("output_on",1),("sample_ms",0),("boot_id","bad")]:
            obj=fixture();obj[key]=value
            if key=="sample_ms": obj["uptime_ms"]=5000
            with self.subTest(key=key),self.assertRaises((ValueError,KeyError)):
                telemetry(obj,"spark01")

    def test_json_limits(self):
        for value in [b'{"a":1,"a":2}',b'{"x":NaN}',b'[]',b' '*2049]:
            with self.subTest(value=value[:30]),self.assertRaises(ValueError): decode(value)

    def test_inconsistent_valid_mask(self):
        obj=fixture();obj["valid"]=0
        with self.assertRaises(ValueError):telemetry(obj,"spark01")

    def test_status_and_ack(self):
        self.assertEqual(record("status",{"device_id":"spark01","online":False},"spark01")[1],{"online":False})
        obj=dict(device_id="spark01",boot_id="0123456789abcdef",command_id="a1",accepted=False,
                 output_on=False,uptime_ms=10,reason="local_override")
        self.assertFalse(record("ack",obj,"spark01")[1]["accepted"])

    def test_wrong_device(self):
        with self.assertRaises(ValueError):telemetry(fixture(),"someone_else")

    def test_uptime_wrap(self):
        obj=fixture();obj.update(uptime_ms=20,sample_ms=0xfffffff0)
        telemetry(obj,"spark01")

class OutboxTests(unittest.TestCase):
    def test_durable_retry_and_duplicate(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"outbox.db"
            box=Outbox(path)
            self.assertTrue(box.put("original timestamp and fields","boot:1"))
            self.assertFalse(box.put("duplicate","boot:1"))
            rows=box.batch();self.assertEqual(len(rows),1)
            box.db.close()
            box=Outbox(path)
            self.assertEqual(box.batch(),rows)
            box.done(rows);self.assertFalse(box.batch())
            self.assertFalse(box.put("duplicate after delivery","boot:1"))
            box.db.close()

if __name__=="__main__":unittest.main()
