"""MO2 plugin for the disposable RoutesQA instance only. All logs stay in the lab."""
from pathlib import Path
import mobase
from PyQt6.QtCore import QStandardPaths

class JourneyLabLogs(mobase.IPlugin, mobase.IPluginFileMapper):
    def __init__(self):
        mobase.IPlugin.__init__(self)
        mobase.IPluginFileMapper.__init__(self)

    def name(self): return "RoutesQA log mapping"
    def author(self): return "RoadsBetweenFO4"
    def version(self): return mobase.VersionInfo("1.0.0")
    def description(self): return "Capture F4SE logs for this disposable lab."
    def settings(self): return []
    def isActive(self): return True
    def enabledByDefault(self): return True

    def init(self,organizer):
        self.organizer=organizer
        return True

    def mappings(self):
        root=Path(self.organizer.modsPath()).resolve().parent
        profile=root/"profiles"/"RoutesQA"
        if not ((root/"portable.txt").is_file() and
                (profile/"saves"/"rb-qa-only.txt").is_file() and
                self.organizer.profileName()=="RoutesQA"):
            return []
        logs=root.parent/"TestLogs"
        if not (logs/"rb-qa-only-log.txt").is_file(): return []
        docs=QStandardPaths.writableLocation(QStandardPaths.StandardLocation.DocumentsLocation)
        target=Path(docs)/"My Games"/"Fallout4"/"F4SE"
        return [mobase.Mapping(str(logs),str(target),True,True)]

def createPlugin():
    return JourneyLabLogs()
