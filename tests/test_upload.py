import sys,unittest,subprocess
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from upload import upload
class UploadTests(unittest.TestCase):
    @patch('upload.subprocess.run')
    def test_separate_sdi_exit_one(self,run):
        run.side_effect=[subprocess.CompletedProcess([],0,'verified\n'),subprocess.CompletedProcess([],1,'Info : SDI_PRINTF  ENABLE\n')]
        self.assertEqual(upload('ocd','cfg','node.elf'),0)
        a,b=[c.args[0] for c in run.call_args_list]
        self.assertNotIn('sdi_printf 1',a);self.assertIn('program {node.elf} verify; wlink_reset_resume; exit;',a)
        self.assertIn('sdi_printf 1',b);self.assertNotIn('halt',b)
        self.assertFalse(any('program ' in x for x in b))
    @patch('upload.subprocess.run')
    def test_failed_flash_does_not_enable_sdi(self,run):
        run.return_value=subprocess.CompletedProcess([],2,'flash error\n')
        self.assertEqual(upload('ocd','cfg','node.elf'),2);self.assertEqual(run.call_count,1)
    @patch('upload.subprocess.run')
    def test_unknown_exit_one_warns(self,run):
        run.side_effect=[subprocess.CompletedProcess([],0,''),subprocess.CompletedProcess([],1,'USB error')]
        with patch('upload.print') as output:
            self.assertEqual(upload('ocd','cfg','node.elf'),0)
            self.assertTrue(any('WARNING' in str(c) for c in output.call_args_list))
    @patch('upload.subprocess.run')
    def test_other_error_not_swallowed_as_sdi_success(self,run):
        run.side_effect=[subprocess.CompletedProcess([],0,''),subprocess.CompletedProcess([],3,'SDI_PRINTF ENABLE')]
        with patch('upload.print') as output:
            self.assertEqual(upload('ocd','cfg','node.elf'),0)
            self.assertTrue(any('WARNING' in str(c) for c in output.call_args_list))
if __name__=='__main__':unittest.main()
