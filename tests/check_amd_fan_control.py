# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 TST Miner contributors
import importlib.util
from pathlib import Path
import tempfile
import unittest

spec=importlib.util.spec_from_file_location('fan',Path(__file__).parents[1]/'tools/amd_fan_control.py')
fan=importlib.util.module_from_spec(spec);spec.loader.exec_module(fan)

supervisor_spec=importlib.util.spec_from_file_location('supervisor',Path(__file__).parents[1]/'tools/opencl_supervise.py')
supervisor=importlib.util.module_from_spec(supervisor_spec);supervisor_spec.loader.exec_module(supervisor)

class FanTests(unittest.TestCase):
    def test_bounded_curve(self):
        self.assertEqual(fan.curve(dict(edge=25,junction=30,mem=30)),102)
        for t in range(1,149):
            self.assertTrue(102 <= fan.curve(dict(edge=t,junction=t,mem=t)) <= 255)
        self.assertEqual(fan.curve(dict(edge=50,junction=90,mem=60)),255)
        self.assertEqual(fan.curve(dict(edge=50,junction=60,mem=80)),255)
    def test_quantized_readback_accepted(self):
        # Write/readback pairs measured on the development 1002:687f (Linux 7.0 amdgpu).
        for written, observed in ((102,102),(110,109),(128,126),(153,153),(179,177),
                                  (204,204),(230,228),(255,255),(200,198),(140,139)):
            self.assertTrue(fan.readback_ok(written,observed))
        for written, observed in ((128,34),(255,102),(102,255),(140,130)):
            self.assertFalse(fan.readback_ok(written,observed))
    def test_invalid_sensors(self):
        for values in ({},dict(edge=0,junction=50,mem=50),dict(edge=50,junction=150,mem=50)):
            with self.assertRaises(ValueError):fan.curve(values)
    def test_identity_rejection(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);device=root/'0000:01:00.0';device.mkdir()
            (device/'vendor').write_text('0x1002');(device/'device').write_text('0x6863')
            with self.assertRaises(ValueError):fan.identify(device.name,root)
            with self.assertRaises(ValueError):fan.identify('../etc',root)
    def fake_device(self,root,device_id='0x687f'):
        device=root/'0000:08:00.0';device.mkdir()
        (device/'vendor').write_text('0x1002');(device/'device').write_text(device_id)
        (root/'drivers'/'amdgpu').mkdir(parents=True);(root/'drivers'/'vfio-pci').mkdir()
        return device
    def attach(self,device,root,driver='amdgpu',files=('name','pwm1','pwm1_enable','fan1_input')):
        (device/'driver').symlink_to(root/'drivers'/driver)
        hwmon=device/'hwmon'/'hwmon3';hwmon.mkdir(parents=True)
        for name in files:(hwmon/name).write_text('amdgpu' if name=='name' else '2')
        return hwmon
    def waiter(self,root,timeout=120,on_poll=None):
        clock={'t':0.0,'polls':0}
        def sleep(seconds):
            clock['t']+=seconds;clock['polls']+=1
            if on_poll:on_poll(clock['polls'])
        result=lambda:fan.wait_ready('0000:08:00.0',timeout,root,clock=lambda:clock['t'],sleep=sleep)
        return result,clock
    def test_waits_for_driver_and_hwmon_then_proceeds(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);device=self.fake_device(root);found={}
            def boot(polls):  # amdgpu binds after ~5 s, as measured at boot on the development host
                if polls==10:found['hwmon']=self.attach(device,root)
            ready,clock=self.waiter(root,on_poll=boot)
            self.assertEqual(ready(),found['hwmon']);self.assertEqual(clock['polls'],10)
    def test_incomplete_hwmon_is_waited_for(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);device=self.fake_device(root);hwmon=self.attach(device,root,files=('name',))
            def late(polls):
                if polls==3:
                    for name in ('pwm1','pwm1_enable','fan1_input'):(hwmon/name).write_text('2')
            ready,clock=self.waiter(root,on_poll=late)
            self.assertEqual(ready(),hwmon);self.assertEqual(clock['polls'],3)
    def test_readiness_is_bounded(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);self.fake_device(root)
            ready,clock=self.waiter(root,timeout=30)
            with self.assertRaisesRegex(TimeoutError,'not ready after 30 s: no driver bound'):ready()
            self.assertLessEqual(clock['t'],30+fan.READY_POLL)
    def test_genuine_failures_are_not_retried(self):
        for case in ('frontier','vfio','two_hwmons'):
            with tempfile.TemporaryDirectory() as d:
                root=Path(d);device=self.fake_device(root,'0x6863' if case=='frontier' else '0x687f')
                if case=='vfio':self.attach(device,root,driver='vfio-pci')
                if case=='two_hwmons':
                    self.attach(device,root);extra=device/'hwmon'/'hwmon4';extra.mkdir();(extra/'name').write_text('amdgpu')
                ready,clock=self.waiter(root)
                with self.assertRaises(ValueError):ready()
                self.assertEqual(clock['polls'],0,case)
    def test_atomic_status(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/'status.json';fan.publish(path,dict(healthy=True))
            self.assertIn('true',path.read_text());self.assertFalse(path.with_suffix('.tmp').exists())

    def test_supervisor_fan_interlock(self):
        with tempfile.TemporaryDirectory() as d:
            import json
            root=Path(d);pci='0000:01:00.0';hwmon=root/'hwmon';hwmon.mkdir()
            (hwmon/'pwm1_enable').write_text('1');(hwmon/'fan1_input').write_text('2000');(hwmon/'pwm1').write_text('102')
            state=dict(pci_bus=pci,monotonic=100,healthy=True,fan_rpm=2000)
            status=root/(pci+'.json');status.write_text(json.dumps(state))
            self.assertEqual(supervisor.validate_fan(pci,hwmon,root,100),(2000,102))
            for change in (dict(monotonic=94),dict(healthy=False),dict(pci_bus='0000:02:00.0'),dict(fan_rpm=0)):
                status.write_text(json.dumps(state|change))
                with self.assertRaises(RuntimeError):supervisor.validate_fan(pci,hwmon,root,100)
            status.write_text(json.dumps(state));(hwmon/'pwm1_enable').write_text('2')
            with self.assertRaises(RuntimeError):supervisor.validate_fan(pci,hwmon,root,100)
            (hwmon/'pwm1_enable').write_text('1');(hwmon/'fan1_input').write_text('0')
            with self.assertRaises(RuntimeError):supervisor.validate_fan(pci,hwmon,root,100)

    def test_optional_activity(self):
        with tempfile.TemporaryDirectory() as d:
            device=Path(d);hwmon=device/'hwmon';hwmon.mkdir()
            (hwmon/'freq1_input').write_text('1234000000')
            (hwmon/'freq2_input').write_text('800000000')
            (device/'gpu_busy_percent').write_text('72')
            values=supervisor.read_activity(device,hwmon)
            self.assertEqual(values,dict(gpu_clock_mhz=1234.0,memory_clock_mhz=800.0,
                                        gpu_busy_percent=72,memory_busy_percent=None))
            for bad in ('invalid','-1','101'):
                (device/'gpu_busy_percent').write_text(bad)
                self.assertIsNone(supervisor.read_activity(device,hwmon)['gpu_busy_percent'])
            (hwmon/'freq1_input').unlink()
            self.assertIsNone(supervisor.read_activity(device,hwmon)['gpu_clock_mhz'])

    def test_restore_respects_ownership(self):
        with tempfile.TemporaryDirectory() as d:
            import json
            root=Path(d);hwmon=root/'hwmon';hwmon.mkdir()
            (hwmon/'pwm1_enable').write_text('1');(hwmon/'pwm1').write_text('102')
            marker=root/'owner.json';status=root/'status.json';pci='0000:01:00.0'
            self.assertFalse(fan.restore_owned(hwmon,marker,status,pci))
            self.assertEqual((hwmon/'pwm1_enable').read_text(),'1')
            marker.write_text(json.dumps(dict(pci_bus=pci,mode=2,pwm=24)))
            self.assertTrue(fan.restore_owned(hwmon,marker,status,pci))
            self.assertEqual((hwmon/'pwm1_enable').read_text(),'2')
            self.assertEqual((hwmon/'pwm1').read_text(),'24');self.assertFalse(marker.exists())

if __name__=='__main__':unittest.main()
