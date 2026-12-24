# Writes a session as Tandem saved it before there were docks, for session.js.
import json,os,sys
f,d=sys.argv[1:]
os.makedirs(d,exist_ok=True)
json.dump({"panes":[{"cur":1,"tabs":[{"path":f+"\\A"},{"path":f+"\\B"}],"zoom":100},{"cur":0,"tabs":[{"path":f+"\\Big"}],"zoom":100}],"active":0,"dual":True,"tree":True,"details":True,"sideWidth":333,"bottomHeight":301,
 "bottom":{"on":True,"shut":False,"console":False,"tools":[{"addon":"find-files","title":"Find files","fit":False,"front":True},{"addon":"git","title":"Git","fit":False,"front":False}]},"split":.5,"settings":{}},open(d+"\\session.json","w"))
