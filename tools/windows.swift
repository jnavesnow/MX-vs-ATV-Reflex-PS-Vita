import CoreGraphics
for w in CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as! [[String: Any]] where (w["kCGWindowOwnerName"] as? String) == "Vita3K" { print(w["kCGWindowOwnerPID"]!, w["kCGWindowNumber"]!, w["kCGWindowLayer"]!, (w["kCGWindowBounds"] as! [String: Any])["Width"]!, (w["kCGWindowBounds"] as! [String: Any])["Height"]!) }
