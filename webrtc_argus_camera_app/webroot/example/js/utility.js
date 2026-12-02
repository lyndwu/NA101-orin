/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

const HOST_NAME = window.location.hostname;
const PORT = window.location.port;
const PROTOCOL = window.location.protocol;
const BASE_URL = PROTOCOL + String("//") + HOST_NAME + String(":") + PORT + String("/api/");

/**
 * populate the camera list after fetching it
 */
function onGetCameraList(cameraList) {
    var select = document.getElementById("selectCamera");
    for(var i = 0; i < cameraList.length; i++) {
    var camera = cameraList[i].name;
    var el = document.createElement("option");
    el.textContent = camera;
    el.value = camera;
    select.appendChild(el);
    }
}

/**
 * fetch the camera list
 */
function getCameraList() {
    window.isRecordedPlayback = false;
    window.startTime = null;
    window.endTime = null;
    window.speed = 1;
    fetch(`${BASE_URL + 'device/list'}`)
    .then(response => response.text())
    .then(data => JSON.parse(data))
    .then(cameraList => {
        if(cameraList == null) {
            simpleToast(`Camera list is empty, please refresh`);
        }
        window.cameraList = cameraList;
        onGetCameraList(cameraList);
    })
    .catch((error) => {
        errorHandler(error);
    });
}

/**
 * Whenver user selects the camera check for its
 * authentication status. If its not authenticated then display
 * a lock icon.
 */
function checkCameraAuth() {
    var selectedCameraName = document.getElementById("selectCamera").value;
    for(let i = 0; i < window.cameraList.length; i++) {
        if(window.cameraList[i].name === selectedCameraName) {
            window.selectedCameraId = window.cameraList[i].id;
            break;
        }
    }
    if(window.selectedCameraId == null) {
        alert("Camera not found");
        return;
    }
    fetch(`${BASE_URL + 'device/status'}`)
    .then(response => response.text())
    .then(data => JSON.parse(data))
    .then(authCameraList => {
        let found = false;
        var lockIcon = document.getElementById("lockIcon");
        for (var cameraId in authCameraList) {
            if (authCameraList.hasOwnProperty(cameraId) &&
                    authCameraList[cameraId].error_code === "NoError" &&
                    cameraId === window.selectedCameraId) {
                lockIcon.style.display = "none";
                found = true;
                break;
            }
        }
        if(!found) {
            lockIcon.style.display = "inline";
        }
    })
    .catch((error) => {
        errorHandler(error);
    });
}

/**
 * Authenticate selected camera
 */
function onAuthenticate() {
    const jsonPayload = {
        username : document.getElementById("username").value,
        password : document.getElementById("password").value,
    }
    fetch(`${BASE_URL + `device/${window.selectedCameraId}/credentials`}`,{
        method: 'POST',
        headers: {
            'Content-Type': 'application/json',
        },
        body: JSON.stringify(jsonPayload),
    })
    .then(response => response.text())
    .then(data => JSON.parse(data))
    .then(isAuthenticated => {
        onCloseModal();
        if(isAuthenticated === true) {
            simpleToast("Camera authenticated");
            var lockIcon = document.getElementById("lockIcon");
            lockIcon.style.display = "none";
        }
        else {
            onCloseModal();
            simpleToast("Failed to authenticated camera !");
        }
    })
    .catch((error) => {
        errorHandler(error);
    });
}

/**
 * enable-disable video controls
 */
function enableVideoControls() {
    var controls = document.getElementsByClassName("video-controls");
    for(var i = 0; i < controls.length; i++) {
        controls[i].disabled = false;
    }
}

function disableVideoControls() {
    var controls = document.getElementsByClassName("video-controls");
    for(var i = 0; i < controls.length; i++) {
        controls[i].disabled = true;
    }
}

function enableDefaultControls() {
    var controls = document.getElementsByClassName("video-controls-always-show");
    for(var i = 0; i < controls.length; i++) {
        controls[i].disabled = false;
    }
}

function disableDefaultControls() {
    var controls = document.getElementsByClassName("video-controls-always-show");
    for(var i = 0; i < controls.length; i++) {
        controls[i].disabled = true;
    }
}

/**
 * simple toast message generator. Toast message displayed for
 * three seconds
 */
function simpleToast(message = "notification message...") {
  var toast = document.getElementById("simpleToast");
  toast.className = "show";
    toast.innerHTML = `<span>${message}</span>`;
  setTimeout(function(){ toast.className = toast.className.replace("show", ""); }, 3000);
}

/**
 * handle all errors and display toast message
 */
function errorHandler(error) {
    if(error.hasOwnProperty("response") &&
        error.hasOwnProperty("data") &&
        error.hasOwnProperty("error_message")) {
            simpleToast(error.response.data.error_message);
    }
    else {
        simpleToast(error);
    }
}

/**
 * regex to check UTC date format
 */
function isIsoDate(str) {
  if (!/\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}.\d{3}Z/.test(str)) return false;
  var d = new Date(str);
  return d.toISOString()===str;
}

/**
 * fetch camera list once when page loads
 */
getCameraList();
