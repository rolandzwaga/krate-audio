<?xml version="1.0" encoding="UTF-8"?>
<!-- Identity transform: serializes a .uidesc exactly as the zoom stylesheets do, so a spliced file can be compared
     byte for byte with the full XSLT output (splice-block.js). -->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>
  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>
</xsl:stylesheet>
