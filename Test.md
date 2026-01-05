# Test Procedure

Each time I test the code, I do the following:

1. Confirm that the serial output is working
2. Log into the Meshcore App
3. Remove any copies of the sensor I may already have
4. Send a Zero Hop advert from the node I'm using to establish the public key on the sensor
5. Discover the sensor node:
   1. Use the upper right hamburger menu
   2. Select Tools
   3. Select Discover Nearby Nodes
   4. Press Discover Sensors
   5. Tap the Add button to add the sensor
6. Tap the Telemetry button
7. Observe that Temperature and Relative Humidity are successfully recieved.
