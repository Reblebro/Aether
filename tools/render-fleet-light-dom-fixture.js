"use strict";
const fs=require("node:fs");
const moduleText=fs.readFileSync("tools/test-fleet-status.js","utf8");
const snippet=moduleText.slice(moduleText.indexOf("function scriptMacro"),moduleText.indexOf("const url"));
eval(snippet+"\nprocess.stdout.write(fs.readFileSync('tools/fleet-light-dom-fixture.html','utf8').replace('__FLEET_STATUS_SOURCE__',()=>JSON.stringify(source)));");
